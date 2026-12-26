// Host loopback HTTP/1.1 C++17 runner exercising `AcceleratorClient` and
// `AcceleratorSession` directly over a real TCP socket against the live Claw4
// Family Backend (`POST /api/v1/devices/challenge|auth` ->
// `/api/v1/children/{child_id}/accelerator/*`) backed by an isolated
// `learning-accelerator` test profile!
//
// Command-line driven from `tools/v6/verify_isolated_accelerator_e2e.py` so the
// Python test harness orchestrates curriculum/parent approvals on the isolated
// test server while ALL device protocol traffic runs through compiled C++17!
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "accelerator/accelerator_client.h"
#include "accelerator/accelerator_codec.h"
#include "accelerator/accelerator_session.h"
#include "sync/backend_client.h"

namespace {

class WinSockLoopbackTransport final : public claw4::sync::HttpTransport {
 public:
  WinSockLoopbackTransport() {
    WSADATA wsa{};
    const int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    assert(rc == 0);
  }
  ~WinSockLoopbackTransport() override { WSACleanup(); }

  claw4::sync::HttpResponse request(
      const std::string& method, const std::string& url,
      const std::vector<std::pair<std::string, std::string>>& headers,
      const std::string& body, int64_t timeout_ms) override {
    // Parse `http://127.0.0.1:<port>/<path>`
    const std::string prefix = "http://127.0.0.1:";
    if (url.rfind(prefix, 0) != 0) return {};
    const auto slash = url.find('/', prefix.size());
    const std::string port_str =
        slash == std::string::npos
            ? url.substr(prefix.size())
            : url.substr(prefix.size(), slash - prefix.size());
    const std::string path =
        slash == std::string::npos ? "/" : url.substr(slash);
    const int port = std::atoi(port_str.c_str());
    if (port <= 0 || port > 65535) return {};

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return {};
    const DWORD tv = timeout_ms > 0 ? static_cast<DWORD>(timeout_ms) : 5000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv),
               sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv),
               sizeof(tv));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
      closesocket(sock);
      return {};
    }

    std::ostringstream req;
    req << method << " " << path << " HTTP/1.1\r\n"
        << "Host: 127.0.0.1:" << port << "\r\n"
        << "Connection: close\r\n";
    for (const auto& [k, v] : headers) {
      req << k << ": " << v << "\r\n";
    }
    if (method == "POST") {
      req << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n" << body;
    const std::string wire = req.str();

    std::size_t sent = 0;
    while (sent < wire.size()) {
      const int n = send(sock, wire.data() + sent,
                         static_cast<int>(wire.size() - sent), 0);
      if (n <= 0) {
        closesocket(sock);
        return {};
      }
      sent += static_cast<std::size_t>(n);
    }

    std::string raw;
    char buf[4096];
    for (;;) {
      const int n = recv(sock, buf, sizeof(buf), 0);
      if (n <= 0) break;
      raw.append(buf, static_cast<std::size_t>(n));
    }
    closesocket(sock);

    const auto hdr_end = raw.find("\r\n\r\n");
    if (hdr_end == std::string::npos) return {};
    const std::string hdrs = raw.substr(0, hdr_end);
    std::string resp_body = raw.substr(hdr_end + 4);

    // Parse status code from `HTTP/1.1 200 OK`
    const auto sp1 = hdrs.find(' ');
    if (sp1 == std::string::npos) return {};
    const int status = std::atoi(hdrs.c_str() + sp1 + 1);
    if (status <= 0) return {};

    // Handle Transfer-Encoding: chunked if present
    std::string lower_hdrs = hdrs;
    for (char& c : lower_hdrs) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (lower_hdrs.find("transfer-encoding: chunked") != std::string::npos) {
      std::string unchunked;
      std::size_t pos = 0;
      while (pos < resp_body.size()) {
        const auto crlf = resp_body.find("\r\n", pos);
        if (crlf == std::string::npos) break;
        const std::size_t chunk_len =
            std::strtoull(resp_body.substr(pos, crlf - pos).c_str(), nullptr, 16);
        pos = crlf + 2;
        if (chunk_len == 0) break;
        if (pos + chunk_len > resp_body.size()) break;
        unchunked.append(resp_body, pos, chunk_len);
        pos += chunk_len + 2;
      }
      resp_body = std::move(unchunked);
    }

    return {true, status, std::move(resp_body)};
  }
};

std::string JsonEscape(const std::string& s) {
  std::ostringstream out;
  out << '"';
  for (unsigned char ch : s) {
    if (ch == '"') out << "\\\"";
    else if (ch == '\\') out << "\\\\";
    else if (ch == '\n') out << "\\n";
    else if (ch == '\r') out << "\\r";
    else if (ch == '\t') out << "\\t";
    else out << static_cast<char>(ch);
  }
  out << '"';
  return out.str();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr,
                 "Usage: accelerator_host_cli <base_url> <route_prefix> <bearer_token> <cmd> [args...]\n");
    return 2;
  }
  const std::string base_url = argv[1];
  const std::string route_prefix = argv[2];
  const std::string token = argv[3];
  const std::string cmd = argv[4];

  WinSockLoopbackTransport transport;
  using namespace claw4::accelerator;
  AcceleratorClient client(transport, base_url, route_prefix, 5000);
  if (token != "NONE") client.setBearerToken(token);

  if (cmd == "today") {
    SummarySnapshot s;
    const auto out = client.fetchToday(s);
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"error\":" << static_cast<int>(out.error)
              << ",\"student\":" << JsonEscape(s.student)
              << ",\"grade\":" << JsonEscape(s.grade)
              << ",\"semesterKey\":" << JsonEscape(s.semester_key)
              << ",\"today\":" << JsonEscape(s.today)
              << ",\"revision\":" << s.revision
              << ",\"cards\":" << s.counts.cards
              << ",\"questions\":" << s.counts.questions
              << ",\"earned\":" << s.earned
              << ",\"availableCoins\":" << s.available_coins
              << ",\"checkedToday\":" << (s.checked_today ? "true" : "false")
              << ",\"completedCoreCount\":" << s.completed_core_count
              << ",\"taskCount\":" << s.task_count << "}\n";
    return 0;
  }

  if (cmd == "card") {
    const std::string subject = argc >= 6 ? argv[5] : "";
    LessonResponse l;
    const auto out = client.fetchCard(subject, l);
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"subjects\":" << l.subjects.size()
              << ",\"hasCard\":" << (l.card.has_value() ? "true" : "false")
              << ",\"revision\":" << l.summary.revision
              << ",\"student\":" << JsonEscape(l.summary.student)
              << ",\"today\":" << JsonEscape(l.summary.today);
    if (l.card) {
      std::cout << ",\"id\":" << JsonEscape(l.card->id)
                << ",\"grade\":" << JsonEscape(l.card->grade)
                << ",\"subject\":" << JsonEscape(l.card->subject)
                << ",\"term\":" << JsonEscape(l.card->course.term)
                << ",\"edition\":" << JsonEscape(l.card->course.edition)
                << ",\"unit\":" << JsonEscape(l.card->course.unit)
                << ",\"topic\":" << JsonEscape(l.card->course.topic);
    }
    std::cout << "}\n";
    return 0;
  }

  if (cmd == "question") {
    const std::string subject = argc >= 6 ? argv[5] : "";
    LessonResponse l;
    const auto out = client.fetchQuestion(subject, l);
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"subjects\":" << l.subjects.size()
              << ",\"hasQuestion\":" << (l.question.has_value() ? "true" : "false")
              << ",\"revision\":" << l.summary.revision
              << ",\"student\":" << JsonEscape(l.summary.student)
              << ",\"today\":" << JsonEscape(l.summary.today);
    if (l.question) {
      std::cout << ",\"id\":" << JsonEscape(l.question->id)
                << ",\"grade\":" << JsonEscape(l.question->grade)
                << ",\"subject\":" << JsonEscape(l.question->subject)
                << ",\"term\":" << JsonEscape(l.question->course.term)
                << ",\"edition\":" << JsonEscape(l.question->course.edition)
                << ",\"unit\":" << JsonEscape(l.question->course.unit)
                << ",\"topic\":" << JsonEscape(l.question->course.topic)
                << ",\"stem\":" << JsonEscape(l.question->stem)
                << ",\"optionCount\":" << l.question->options.size();
    }
    std::cout << "}\n";
    return 0;
  }

  if (cmd == "review" && argc >= 9) {
    const ItemVersion ver{argv[5], std::stoll(argv[6]), argv[7]};
    const std::string id = argv[8];
    const std::string r_str = argc >= 10 ? argv[9] : "good";
    CardRating r = CardRating::Good;
    if (r_str == "again") r = CardRating::Again;
    else if (r_str == "hard") r = CardRating::Hard;
    else if (r_str == "easy") r = CardRating::Easy;
    WriteResponse w;
    const auto out = client.submitCardReview(ver, id, r, w);
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"error\":" << static_cast<int>(out.error)
              << ",\"revision\":" << w.summary.revision
              << ",\"cards\":" << w.summary.counts.cards
              << ",\"earned\":" << w.summary.earned << "}\n";
    return 0;
  }

  if (cmd == "answer" && argc >= 10) {
    const ItemVersion ver{argv[5], std::stoll(argv[6]), argv[7]};
    const std::string id = argv[8];
    const int choice = std::atoi(argv[9]);
    WriteResponse w;
    const auto out = client.submitAnswer(ver, id, choice, w);
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"error\":" << static_cast<int>(out.error)
              << ",\"revision\":" << w.summary.revision
              << ",\"questions\":" << w.summary.counts.questions
              << ",\"earned\":" << w.summary.earned;
    if (w.result) {
      std::cout << ",\"correct\":" << (w.result->correct ? "true" : "false")
                << ",\"answer\":" << w.result->answer;
    }
    std::cout << "}\n";
    return 0;
  }

  if (cmd == "checkin" && argc >= 9) {
    const ItemVersion ver{argv[5], std::stoll(argv[6]), argv[7]};
    const std::string task_id = argv[8];
    MathCheckinMode mode = MathCheckinMode::None;
    if (argc >= 10) {
      const std::string m = argv[9];
      if (m == "normal") mode = MathCheckinMode::Normal;
      else if (m == "hard") mode = MathCheckinMode::Hard;
    }
    WriteResponse w;
    const auto out = client.submitCheckin(ver, task_id, mode, w);
    int st_code = 0;
    const auto it = w.summary.counts.offline.find(task_id);
    if (it != w.summary.counts.offline.end()) {
      st_code = static_cast<int>(it->second.status);
    }
    std::cout << "{\"ok\":" << (out.ok() ? "true" : "false")
              << ",\"status\":" << out.http_status
              << ",\"error\":" << static_cast<int>(out.error)
              << ",\"revision\":" << w.summary.revision
              << ",\"offlineStatus\":" << st_code
              << ",\"earned\":" << w.summary.earned << "}\n";
    return 0;
  }

  std::fprintf(stderr, "Unknown command: %s\n", cmd.c_str());
  return 2;
}
