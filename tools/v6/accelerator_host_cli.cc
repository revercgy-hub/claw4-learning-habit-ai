// CLI for isolated device protocol tests, using the same transport as the LVGL fixture.
#include "accelerator_loopback.h"

namespace {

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
