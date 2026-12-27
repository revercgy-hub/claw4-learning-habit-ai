#pragma once
// Windows host fixtures only. Never connect outside IPv4 loopback.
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
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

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
