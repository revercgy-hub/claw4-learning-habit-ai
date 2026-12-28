// Host C++17 contract, boundary, concurrency, and state-machine tests for
// Learning Accelerator v1 integration (Issue #1 Phase 1 & Phase 2).
#include <cstdio>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "accelerator/accelerator_client.h"
#include "accelerator/accelerator_codec.h"
#include "accelerator/accelerator_session.h"
#include "accelerator/accelerator_text.h"
#include "fakes/synthetic_accelerator_fixtures.h"

namespace {

using namespace claw4::accelerator;

int g_fail = 0;
#define CHECK(expr)                                                     \
  do {                                                                  \
    if (!(expr)) {                                                      \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);       \
      ++g_fail;                                                         \
    }                                                                   \
  } while (0)

struct RecordedCall {
  std::string method;
  std::string url;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;
};

class ScriptedTransport final : public claw4::sync::HttpTransport {
 public:
  std::vector<claw4::sync::HttpResponse> queue;
  std::vector<RecordedCall> calls;

  claw4::sync::HttpResponse request(
      const std::string& method, const std::string& url,
      const std::vector<std::pair<std::string, std::string>>& headers,
      const std::string& body, int64_t) override {
    calls.push_back({method, url, headers, body});
    if (queue.empty()) return {};
    auto next = queue.front();
    queue.erase(queue.begin());
    return next;
  }
};

void TestTextAndFormulaFormatting() {
  // Bold, italic, headings, line breaks, and common middle-school math.
  const auto f1 = FormatAcceleratorText(
      "### 重点概念\n> **有理数**包括*整数*与*分数*。\n"
      "比较 $-2$、$\\frac{a+1}{b}$、$\\sqrt{3}$、$x^{2} \\ge 0$ 与 $\\angle A = 60^\\circ$。");
  CHECK(!f1.unsupported_formula);
  CHECK(f1.has_math);
  CHECK(f1.text.find("###") == std::string::npos);
  CHECK(f1.text.find("**") == std::string::npos);
  CHECK(f1.text.find("(a+1)/b") != std::string::npos);
  CHECK(f1.text.find("√3") != std::string::npos);
  CHECK(f1.text.find("x^2") != std::string::npos);
  CHECK(f1.text.find("≥") != std::string::npos);
  CHECK(f1.text.find("∠A = 60°") != std::string::npos);

  // Complex/unrenderable LaTeX must be flagged so we never present broken formulas.
  const auto f_bad1 = FormatAcceleratorText(
      "求 $$\\begin{pmatrix}1 & 0\\\\0 & 1\\end{pmatrix}$$ 的秩");
  CHECK(f_bad1.unsupported_formula);

  const auto f_bad2 = FormatAcceleratorText("未知宏 $\\customUnknownMacro{x}{y}$ 测试");
  CHECK(f_bad2.unsupported_formula);

  const auto f_bad3 = FormatAcceleratorText("未闭合公式 $$x + 1");
  CHECK(f_bad3.unsupported_formula);

  CHECK(FormatGradeSemesterLabel("grade7", "7-1") == "七年级上册");
  CHECK(FormatGradeSemesterLabel("grade8", "8-2") == "八年级下册");
  CHECK(FormatGradeSemesterLabel("grade9", "9-1") == "九年级上册");
}

void TestCodecBoundariesAndOptions() {
  SummarySnapshot s;
  CHECK(DecodeSummaryResponse(fixtures::kTodaySummaryV1, s));
  CHECK(s.student == "demo_7");
  CHECK(s.name == "测试学生");
  CHECK(s.grade == "grade7");
  CHECK(s.semester_key == "7-1");
  CHECK(s.today == "2026-12-26");
  CHECK(s.revision == 12);
  CHECK(s.month_days.empty());
  auto withCalendar = [](std::string days) {
    std::string json = fixtures::kTodaySummaryV1;
    json.insert(json.find('{') + 1, R"("monthDays":")" + days + R"(",)");
    return json;
  };
  SummarySnapshot monthly;
  CHECK(DecodeSummaryResponse(withCalendar(std::string(31, '1')), monthly));
  CHECK(monthly.month_days == std::string(31, '1'));
  CHECK(!DecodeSummaryResponse(withCalendar(std::string(27, '1')), monthly));
  CHECK(!DecodeSummaryResponse(withCalendar(std::string(31, 'x')), monthly));
  CHECK(s.goals.questions == 20 && s.goals.cards == 15);
  CHECK(s.offline.size() == 3);
  CHECK(s.task_count == 5 && s.completed_core_count == 0);

  // Compatibility with legacy taskCount=2 records.
  SummarySnapshot legacy;
  CHECK(DecodeSummaryResponse(fixtures::kLegacySummaryTaskCount2, legacy));
  CHECK(legacy.task_count == 2 && legacy.completed_core_count == 2);
  CHECK(legacy.checked_today && legacy.available_coins == 50);

  // Missing required fields -> rejected.
  CHECK(!DecodeSummaryResponse("{\"student\":\"demo_7\",\"revision\":1}", s));
  // Invalid grade -> rejected.
  CHECK(!DecodeSummaryResponse(
      "{\"student\":\"a\",\"name\":\"b\",\"grade\":\"grade6\",\"semesterKey\":\"6-1\","
      "\"today\":\"2026-12-26\",\"revision\":0,\"counts\":{\"questions\":0,\"cards\":0},"
      "\"goals\":{\"questions\":20,\"cards\":15},\"offline\":[],\"availableCoins\":0,"
      "\"earned\":0,\"checkedToday\":false,\"streak\":0,\"taskCount\":5,\"completedCoreCount\":0}",
      s));

  // Chinese ID card + Beishida edition course metadata (never inferred from stem/tag).
  LessonResponse card_res;
  CHECK(DecodeCardsResponse(fixtures::kCardMathBeishida, card_res));
  CHECK(card_res.subjects.size() == 2);
  CHECK(card_res.card.has_value());
  CHECK(card_res.card->id == "卡_有理数_01");
  CHECK(card_res.card->course.edition == "北师大版");
  CHECK(card_res.card->course.unit == "第二章 有理数及其运算");
  CHECK(!card_res.card->formula_unsupported);
  CHECK(card_res.card->intervals.easy == "16天后");

  // Empty card response when scope has no due/mapped cards.
  LessonResponse empty_cards;
  CHECK(DecodeCardsResponse(fixtures::kCardsEmptyScope, empty_cards));
  CHECK(!empty_cards.card.has_value());
  CHECK(empty_cards.subjects.empty());

  // 3-option question, 2-option long-text question, 4-option unsupported formula question.
  LessonResponse q3, q2, q4;
  CHECK(DecodeQuestionsResponse(fixtures::kQuestion3Options, q3));
  CHECK(q3.question.has_value() && q3.question->options.size() == 3);
  CHECK(q3.question->id == "题_有理数_01");
  CHECK(!q3.question->formula_unsupported);

  CHECK(DecodeQuestionsResponse(fixtures::kQuestion2OptionsLongText, q2));
  CHECK(q2.question.has_value() && q2.question->options.size() == 2);
  CHECK(q2.question->display_stem.size() > 150);

  CHECK(DecodeQuestionsResponse(fixtures::kQuestion4OptionsComplexFormula, q4));
  CHECK(q4.question.has_value() && q4.question->options.size() == 4);
  CHECK(q4.question->formula_unsupported);

  // Reject 1-option or 5-option questions.
  const std::string bad_1opt =
      std::string(fixtures::kQuestion3Options)
          .replace(std::string(fixtures::kQuestion3Options).find("[\"$3$\",\"$-2$\",\"$0$\"]"),
                   23, "[\"only_one\"]");
  CHECK(!DecodeQuestionsResponse(bad_1opt, q3));
  const std::string bad_5opt =
      std::string(fixtures::kQuestion3Options)
          .replace(std::string(fixtures::kQuestion3Options).find("[\"$3$\",\"$-2$\",\"$0$\"]"),
                   23, "[\"1\",\"2\",\"3\",\"4\",\"5\"]");
  CHECK(!DecodeQuestionsResponse(bad_5opt, q3));

  // POST payload encoding & checkin mode rules.
  const ItemVersion ver{"demo_7", 12, "2026-12-26"};
  CHECK(EncodeCardReviewRequest(ver, "卡_有理数_01", CardRating::Good) ==
        "{\"student\":\"demo_7\",\"revision\":12,\"today\":\"2026-12-26\","
        "\"id\":\"卡_有理数_01\",\"rating\":\"good\"}");
  CHECK(EncodeAnswerRequest(ver, "题_有理数_01", 1) ==
        "{\"student\":\"demo_7\",\"revision\":12,\"today\":\"2026-12-26\","
        "\"id\":\"题_有理数_01\",\"choice\":1}");
  CHECK(EncodeAnswerRequest(ver, "题_有理数_01", -1).empty());
  CHECK(EncodeAnswerRequest(ver, "题_有理数_01", 4).empty());

  // Math checkin MUST include mode (normal/hard); Chinese/English MUST NOT include mode.
  CHECK(EncodeCheckinRequest(ver, "math", MathCheckinMode::None).empty());
  CHECK(EncodeCheckinRequest(ver, "math", MathCheckinMode::Hard) ==
        "{\"student\":\"demo_7\",\"revision\":12,\"today\":\"2026-12-26\","
        "\"id\":\"math\",\"mode\":\"hard\"}");
  CHECK(EncodeCheckinRequest(ver, "chinese", MathCheckinMode::None) ==
        "{\"student\":\"demo_7\",\"revision\":12,\"today\":\"2026-12-26\","
        "\"id\":\"chinese\"}");
  CHECK(EncodeCheckinRequest(ver, "chinese", MathCheckinMode::Normal).empty());
  CHECK(EncodeCheckinRequest(ver, "physics", MathCheckinMode::None).empty());
}

void TestClientSecurityAndErrorClassification() {
  ScriptedTransport transport;
  // Simulator & full-store endpoints must be unconditionally blocked on device client.
  CHECK(!AcceleratorClient::IsSafeEndpointUrl(
      "https://192.168.3.100:8744/api/claw4-simulator/today"));
  CHECK(!AcceleratorClient::IsSafeEndpointUrl(
      "https://192.168.3.100:8744/api/store"));
  CHECK(AcceleratorClient::IsSafeEndpointUrl(
      "https://192.168.3.100:8744/api/v1/children/child-1/accelerator/today"));

  AcceleratorClient bad_client(transport, "https://192.168.3.100:8744",
                               "/api/claw4-simulator");
  bad_client.setBearerToken("tok-1");
  SummarySnapshot snap;
  const auto blocked = bad_client.fetchToday(snap);
  CHECK(blocked.error == ErrorKind::Protocol);
  CHECK(transport.calls.empty());

  // Family backend proxy route + auth / 401 / 409 / 422 / dropped response.
  AcceleratorClient client(
      transport, "https://192.168.3.100:8744",
      AcceleratorClient::FamilyBackendRoutePrefix("child-1"));

  // Missing bearer token -> immediate 401 without network traffic.
  CHECK(client.fetchToday(snap).error == ErrorKind::Unauthorized);
  CHECK(transport.calls.empty());

  client.setBearerToken("device-jwt-token");
  // Verify no X-Claw4-Simulator header is ever sent.
  transport.queue.push_back({true, 200, fixtures::kTodaySummaryV1});
  CHECK(client.fetchToday(snap).ok());
  CHECK(transport.calls.size() == 1);
  CHECK(transport.calls[0].url ==
        "https://192.168.3.100:8744/api/v1/children/child-1/accelerator/today");
  for (const auto& [hk, hv] : transport.calls[0].headers) {
    CHECK(hk != "X-Claw4-Simulator" && hk != "x-claw4-simulator");
    (void)hv;
  }

  // 401 Auth failure
  transport.queue.push_back({true, 401, "{\"error\":\"设备未绑定\"}"});
  const auto r401 = client.fetchToday(snap);
  CHECK(r401.error == ErrorKind::Unauthorized && r401.message == "设备未绑定");

  // 409 Revision / cross-day / student conflict
  WriteResponse wr;
  transport.queue.push_back(
      {true, 409, "{\"error\":\"档案或日期已更新，请刷新进度\"}"});
  const auto r409 = client.submitCardReview(
      {"demo_7", 11, "2026-12-25"}, "卡_有理数_01", CardRating::Good, wr);
  CHECK(r409.error == ErrorKind::Conflict);

  // 422 Out-of-scope or already submitted
  transport.queue.push_back(
      {true, 422, "{\"error\":\"内容无效或已提交，请刷新进度\"}"});
  const auto r422 = client.submitAnswer(
      {"demo_7", 12, "2026-12-26"}, "题_有理数_01", 1, wr);
  CHECK(r422.error == ErrorKind::Rejected);

  // Dropped POST response -> NetworkUncertain (distinct from GET Network error).
  transport.queue.push_back({false, 0, ""});
  const auto r_drop = client.submitAnswer(
      {"demo_7", 12, "2026-12-26"}, "题_有理数_01", 1, wr);
  CHECK(r_drop.error == ErrorKind::NetworkUncertain);
  const ItemVersion v{"demo_7", 12, "2026-12-26"};
  for (int status : {408, 500, 502, 503, 504, 200, 204}) {
    for (int i = 0; i < 4; ++i) transport.queue.push_back({true, status, "{}"});
    CHECK(client.submitAnswer(v, "q", 0, wr).error == ErrorKind::NetworkUncertain);
    CHECK(client.submitCardReview(v, "c", CardRating::Good, wr).error ==
          ErrorKind::NetworkUncertain);
    CHECK(client.submitCheckin(v, "english", MathCheckinMode::None, wr).error ==
          ErrorKind::NetworkUncertain);
    CHECK(client.fetchToday(snap).error != ErrorKind::NetworkUncertain);
  }
  // Syntactically valid stale summary, even on a 200, is not a receipt.
  transport.queue.push_back({true, 200, fixtures::kTodaySummaryV1});
  CHECK(client.submitCardReview(snap.version(), "c", CardRating::Good, wr).error ==
        ErrorKind::NetworkUncertain);
}

void TestSessionConcurrencyLatePacketsCrossDayAndDroppedWrites() {
  AcceleratorSession session;

  // 1. Open Today -> single-flight lock blocks concurrent taps while busy.
  auto req_today = session.openToday();
  CHECK(req_today.has_value() && session.busy());
  CHECK(!session.openCards().has_value());
  CHECK(!session.openQuestions().has_value());

  SummarySnapshot s0;
  CHECK(DecodeSummaryResponse(fixtures::kTodaySummaryV1, s0));
  CHECK(session.completeToday(req_today->seq, {ErrorKind::None, 200, {}}, &s0));
  CHECK(!session.busy());
  CHECK(session.summary().has_value() && session.summary()->revision == 12);

  // 2. Late response rejection: open Cards, then user taps Back (openToday) before
  //    the Cards response arrives. The late Cards packet MUST be ignored.
  auto req_cards_1 = session.openCards("math");
  CHECK(req_cards_1.has_value() && session.mode() == ScreenMode::Cards);
  auto req_back_today = session.openToday();
  CHECK(req_back_today.has_value() && session.mode() == ScreenMode::Today);

  LessonResponse card_lesson;
  CHECK(DecodeCardsResponse(fixtures::kCardMathBeishida, card_lesson));
  CHECK(!session.completeLesson(req_cards_1->seq, {ErrorKind::None, 200, {}},
                                &card_lesson));
  CHECK(session.mode() == ScreenMode::Today && !session.currentCard().has_value());
  CHECK(session.completeToday(req_back_today->seq, {ErrorKind::None, 200, {}}, &s0));

  // 3. Card review flow: cannot rate before flip; background poll disabled on Cards;
  //    alarm preemption preserves flip & version; successful review triggers next card fetch.
  auto req_cards_2 = session.openCards("math");
  CHECK(req_cards_2.has_value());
  CHECK(session.completeLesson(req_cards_2->seq, {ErrorKind::None, 200, {}},
                               &card_lesson));
  CHECK(session.currentCard().has_value());
  CHECK(session.activeItemVersion().revision == 12);
  CHECK(!session.pollBackgroundSummary().has_value());
  CHECK(!session.rateCard(CardRating::Good).has_value());  // Not flipped yet!
  CHECK(session.flipCard());

  // Alarm preemption while card is flipped: touches blocked, state preserved after stop.
  session.setAlarmActive(true);
  CHECK(!session.rateCard(CardRating::Easy).has_value());
  session.setAlarmActive(false);
  CHECK(session.cardFlipped() && session.activeItemVersion().revision == 12);

  auto req_rate = session.rateCard(CardRating::Good);
  CHECK(req_rate.has_value());
  CHECK(req_rate->version.revision == 12 && req_rate->item_id == "卡_有理数_01");
  // Concurrent double-click while submit is in flight is blocked, including openToday!
  CHECK(!session.rateCard(CardRating::Good).has_value());
  CHECK(!session.openToday().has_value());

  WriteResponse rate_ok;
  rate_ok.summary = s0;
  rate_ok.summary.revision = 13;
  rate_ok.summary.counts.cards = 1;
  std::optional<AsyncRequestSpec> follow_up;
  CHECK(session.completeWrite(req_rate->seq, {ErrorKind::None, 200, {}},
                              &rate_ok, follow_up));
  CHECK(follow_up.has_value() && follow_up->kind == AsyncOpKind::FetchCard);
  LessonResponse empty_cards;
  CHECK(DecodeCardsResponse(fixtures::kCardsEmptyScope, empty_cards));
  CHECK(session.completeLesson(follow_up->seq, {ErrorKind::None, 200, {}},
                               &empty_cards));
  CHECK(!session.currentCard().has_value());  // Empty state shown cleanly.

  // 4. Question flow + dropped response (NetworkUncertain) protection:
  //    If POST /answers drops its response, session locks re-submit (`writeUncertain()`)
  //    and forces an explicit refresh rather than replaying with a new revision.
  auto req_q = session.openQuestions("math");
  CHECK(req_q.has_value());
  LessonResponse q_lesson;
  CHECK(DecodeQuestionsResponse(fixtures::kQuestion3Options, q_lesson));
  CHECK(session.completeLesson(req_q->seq, {ErrorKind::None, 200, {}}, &q_lesson));
  CHECK(!session.submitOrNextQuestion().has_value());  // No option chosen yet!
  CHECK(!session.chooseOption(3));                     // Out of 3-option bounds
  CHECK(session.chooseOption(1));

  auto req_ans = session.submitOrNextQuestion();
  CHECK(req_ans.has_value() && req_ans->choice == 1 &&
        req_ans->version.revision == 13);

  std::optional<AsyncRequestSpec> no_follow;
  CHECK(session.completeWrite(
      req_ans->seq,
      {ErrorKind::NetworkUncertain, 0, "连接中断，请刷新确认保存结果"}, nullptr,
      no_follow));
  CHECK(session.writeUncertain());
  // Re-clicking submit MUST NOT replay!
  CHECK(!session.submitOrNextQuestion().has_value());
  CHECK(!session.chooseOption(0));

  // A failed refresh or an out-of-order response cannot unlock submission.
  auto failed = session.refreshCurrent();
  CHECK(failed && session.writeUncertain());
  CHECK(!session.completeLesson(req_ans->seq, {}, &q_lesson));
  CHECK(session.completeLesson(failed->seq, {ErrorKind::Network, 0, ""}, nullptr));
  CHECK(session.writeUncertain() && !session.pollBackgroundSummary());
  CHECK(!session.submitOrNextQuestion());
  // Only successful refresh clears uncertainty.
  auto req_refresh_q = session.refreshCurrent();
  CHECK(req_refresh_q.has_value() &&
        req_refresh_q->kind == AsyncOpKind::FetchQuestion);
  q_lesson.summary.revision = 14;
  CHECK(session.completeLesson(req_refresh_q->seq, {ErrorKind::None, 200, {}},
                               &q_lesson));
  CHECK(!session.writeUncertain());
  CHECK(session.chooseOption(1));
  auto req_ans2 = session.submitOrNextQuestion();
  CHECK(req_ans2.has_value() && req_ans2->version.revision == 14);

  // Cross-day 409 conflict on submit: surfaces error cleanly without auto-replay.
  CHECK(session.completeWrite(
      req_ans2->seq,
      {ErrorKind::Conflict, 409, "档案或日期已更新，请刷新进度"}, nullptr,
      no_follow));
  CHECK(session.errorKind() == ErrorKind::Conflict);

  // Unsupported complex formula question blocks blind option selection, allows skipping/next.
  auto req_q_bad = session.refreshCurrent();
  LessonResponse q_complex;
  CHECK(DecodeQuestionsResponse(fixtures::kQuestion4OptionsComplexFormula,
                                q_complex));
  CHECK(session.completeLesson(req_q_bad->seq, {ErrorKind::None, 200, {}},
                               &q_complex));
  CHECK(session.currentQuestion()->formula_unsupported);
  CHECK(!session.chooseOption(0));
  auto req_skip_unsupported = session.submitOrNextQuestion();
  CHECK(req_skip_unsupported.has_value() &&
        req_skip_unsupported->kind == AsyncOpKind::FetchQuestion);
  CHECK(session.completeLesson(req_skip_unsupported->seq,
                               {ErrorKind::None, 200, {}}, &q_lesson));

  // Normal answer completion -> shows explanation -> second tap fetches next question.
  CHECK(session.chooseOption(1));
  auto req_ans3 = session.submitOrNextQuestion();
  WriteResponse ans_ok;
  ans_ok.summary = q_lesson.summary;
  ans_ok.summary.revision = 15;
  ans_ok.summary.counts.questions = 1;
  ans_ok.result = AnswerResult{true, 1, "$-2$ 小于 $0$。", "-2 小于 0。"};
  CHECK(session.completeWrite(req_ans3->seq, {ErrorKind::None, 200, {}},
                              &ans_ok, no_follow));
  CHECK(session.answerResult().has_value() && session.answerResult()->correct);
  CHECK(!session.chooseOption(0));  // Locked after answer shown.
  auto req_next_q = session.submitOrNextQuestion();
  CHECK(req_next_q.has_value() &&
        req_next_q->kind == AsyncOpKind::FetchQuestion);
  CHECK(session.completeLesson(req_next_q->seq, {ErrorKind::None, 200, {}},
                               &q_lesson));

  // 5. Daily check-in confirmation flow (pending / confirmed / returned + math mode).
  auto req_chk_open = session.openCheckin();
  s0.revision = 15;
  s0.counts.offline["chinese"] = {OfflineStatus::Pending, MathCheckinMode::None};
  s0.counts.offline["english"] = {OfflineStatus::Returned, MathCheckinMode::None};
  CHECK(session.completeToday(req_chk_open->seq, {ErrorKind::None, 200, {}}, &s0));
  CHECK(!session.promptCheckin("chinese"));  // Already pending -> disabled
  CHECK(session.promptCheckin("english"));   // Returned -> re-submittable!
  session.cancelCheckinPrompt();
  CHECK(session.pendingCheckinTaskId().empty());

  CHECK(session.promptCheckin("math"));
  CHECK(!session.confirmCheckin(MathCheckinMode::None).has_value());  // Math needs mode!
  auto req_math_chk = session.confirmCheckin(MathCheckinMode::Hard);
  CHECK(req_math_chk.has_value() && req_math_chk->item_id == "math" &&
        req_math_chk->math_mode == MathCheckinMode::Hard);
  WriteResponse chk_ok;
  chk_ok.summary = s0;
  chk_ok.summary.revision = 16;
  chk_ok.summary.counts.offline["math"] = {OfflineStatus::Pending,
                                           MathCheckinMode::Hard};
  CHECK(session.completeWrite(req_math_chk->seq, {ErrorKind::None, 200, {}},
                              &chk_ok, no_follow));
  CHECK(session.pendingCheckinTaskId().empty());
  CHECK(!session.promptCheckin("math"));  // Now pending -> locked!
}

void TestBundledNextItem() {
  for (bool quiz : {false, true}) {
    for (bool match : {true, false}) {
      AcceleratorSession session;
      auto request = quiz ? session.openQuestions() : session.openCards();
      std::string raw = quiz ? fixtures::kQuestion3Options : fixtures::kCardMathBeishida;
      LessonResponse page;
      CHECK(quiz ? DecodeQuestionsResponse(raw, page) : DecodeCardsResponse(raw, page));
      CHECK(session.completeLesson(request->seq, {}, &page));
      if (quiz) CHECK(session.chooseOption(0));
      else CHECK(session.flipCard());
      auto post = quiz ? session.submitOrNextQuestion() : session.rateCard(CardRating::Good);
      CHECK(post.has_value());
      if (!post) continue;
      const std::string filter;
      const auto encoded = quiz ? EncodeAnswerRequest(post->version, post->item_id, 0, &filter)
                                : EncodeCardReviewRequest(post->version, post->item_id, CardRating::Good, &filter);
      CHECK(encoded.find("nextSubject") != std::string::npos);
      raw.insert(raw.find('{') + 1, R"("nextSubject":"","result":{"correct":true,"answer":0,"explanation":"ok"},)");
      WriteResponse receipt;
      CHECK(DecodeWriteResponse(raw, quiz, receipt));
      CHECK(receipt.next);
      if (!receipt.next) continue;
      ++receipt.summary.revision;
      receipt.next->summary = receipt.summary;
      if (quiz) receipt.next->question->id = "next-question";
      else receipt.next->card->id = "next-card";
      if (!match) receipt.next_subject = "other";
      std::optional<AsyncRequestSpec> follow;
      CHECK(session.completeWrite(post->seq, {}, &receipt, follow));
      if (quiz) {
        CHECK(session.answerResult().has_value());
        follow = session.submitOrNextQuestion();
      }
      CHECK(follow.has_value() == !match);
      if (!match) continue;
      CHECK(!session.busy());
      if (quiz) CHECK(session.chooseOption(0));
      else CHECK(session.flipCard());
      auto second = quiz ? session.submitOrNextQuestion() : session.rateCard(CardRating::Good);
      CHECK(second && second->version.revision == receipt.summary.revision);
      CHECK(second && second->item_id == (quiz ? "next-question" : "next-card"));
    }
  }
}

void TestReviewReadAhead() {
  LessonResponse lesson;
  CHECK(DecodeCardsResponse(fixtures::kCardMathBeishida, lesson));
  lesson.summary.family_roster = true;
  lesson.summary.students = {{lesson.summary.student, "A", lesson.summary.grade}};
  lesson.card->id = "mistake-0";
  lesson.card->review = true;
  AcceleratorSession base;
  auto home = base.openToday();
  CHECK(home && base.completeToday(home->seq, {}, &lesson.summary));
  base.updateCacheClock(100, true);
  auto early = base;
  auto preview = early.prefetchReview();
  CHECK(preview && preview->background && preview->subject == "mistakes-0" && !early.busy());
  CHECK(preview && early.completeLesson(preview->seq, {}, &lesson));
  auto second = early.openReview(false);
  CHECK(early.reviewHit() && early.currentCard() && !early.cardFlipped());
  CHECK(second && second->subject == "mistakes-1" && second->background && !early.busy());
  auto first = base.openReview(false);
  CHECK(first && base.completeLesson(first->seq, {}, &lesson));
  auto read = base.prefetchReview();
  CHECK(read && read->background && read->subject == "mistakes-1" && !base.busy());
  if (!read) return;
  CHECK(!base.prefetchReview() && !base.openReview(true));
  CHECK(base.flipCard() && !base.rateCard(CardRating::Good));
  lesson.card->id = "mistake-1";
  auto ready = base;
  CHECK(ready.completeLesson(read->seq, {}, &lesson));
  CHECK(ready.currentCard()->id == "mistake-0" && ready.cardFlipped());
  auto after = ready.openReview(true);
  CHECK(ready.reviewHit() && ready.currentCard()->id == "mistake-1" && !ready.cardFlipped());
  CHECK(after && after->background && after->subject == "mistakes-2" && !ready.busy());
  auto joined = base;
  CHECK(!joined.openReview(true) && joined.busy());
  CHECK(joined.completeLesson(read->seq, {}, &lesson) && !joined.busy());
  CHECK(joined.currentCard() && joined.currentCard()->id == "mistake-1");
  for (int i = 0; i < 7; ++i) {
    auto s = base;
    auto stale = lesson;
    if (i == 0) stale.summary.revision++;
    if (i == 1) stale.summary.student = "sibling";
    if (i == 2) stale.summary.today = "2026-12-27";
    if (i == 3) stale.summary.semester_key = "8-2";
    if (i == 4) stale.card->id = "mistake-2";
    CHECK(s.completeLesson(read->seq, {}, &stale));
    if (i == 5) s.updateCacheClock(60100,true);
    if (i == 6) s.updateCacheClock(200,false);
    auto retry = s.openReview(true);
    CHECK(retry && !retry->background && retry->subject == "mistakes-1" && !s.reviewHit());
  }
  auto left = base;
  CHECK(left.goBack() && !left.completeLesson(read->seq, {}, &lesson));
  auto denied = base;
  CHECK(denied.completeLesson(read->seq, {ErrorKind::Unauthorized,403,""},nullptr));
  CHECK(!denied.summary() && !denied.currentCard());
  auto failed = base;
  CHECK(failed.completeLesson(read->seq, {ErrorKind::Network,0,""},nullptr));
  CHECK(failed.currentCard() && failed.openReview(true));
  auto last = base;
  lesson.card.reset();
  CHECK(last.completeLesson(read->seq, {}, &lesson));
  CHECK(!last.openReview(true) && last.reviewHit() && !last.currentCard() && !last.busy());
}

void TestOfflineFamilyLesson() {
  LessonResponse quiz, card;
  CHECK(DecodeQuestionsResponse(fixtures::kQuestion3Options, quiz));
  CHECK(DecodeCardsResponse(fixtures::kCardMathBeishida, card));
  const ApiOutcome down{ErrorKind::Network, 0, "offline"};
  const auto prepare = [&](const LessonResponse& lesson) {
    AcceleratorSession s;
    auto summary = lesson.summary;
    summary.family_roster = true;
    summary.students = {{summary.student, "A", summary.grade}, {"sibling", "B", summary.grade}};
    auto req = s.openToday();
    CHECK(s.completeToday(req->seq, {}, &summary));
    s.updateCacheClock(100, true);
    req = lesson.card ? s.openCards("math") : s.openQuestions("math");
    CHECK(s.completeLesson(req->seq, {}, &lesson));
    req = s.openToday();
    CHECK(s.completeToday(req->seq, down, nullptr) && s.offline());
    req = lesson.card ? s.openCards("math") : s.openQuestions("math");
    CHECK(s.completeLesson(req->seq, down, nullptr) && s.offline());
    return s;
  };
  for (int change = 0; change <= 4; ++change) {
    auto s = prepare(quiz);
    CHECK(s.chooseOption(1));
    auto verify = s.submitOrNextQuestion();
    CHECK(verify && verify->kind == AsyncOpKind::FetchQuestion &&
          verify->student == quiz.summary.student);
    CHECK(s.completeLesson(verify->seq, down, nullptr));
    CHECK(s.selectedChoice() == 1 && s.offline());
    verify = s.refreshCurrent();
    auto fresh = quiz;
    if (change == 1) ++fresh.summary.revision;
    if (change == 2) fresh.summary.today = "2030-01-01";
    if (change == 3) fresh.question->id += "-different";
    if (change == 4) std::swap(fresh.question->options[0], fresh.question->options[1]);
    CHECK(s.completeLesson(verify->seq, {}, &fresh) && !s.offline());
    auto confirmed = s.submitOrNextQuestion();
    if (change) CHECK(!s.selectedChoice() && !confirmed);
    else CHECK(confirmed && confirmed->kind == AsyncOpKind::SubmitAnswer && confirmed->choice == 1);
  }
  auto c = prepare(card);
  CHECK(c.flipCard() && !c.rateCard(CardRating::Hard));
  CHECK(c.draftRating() == CardRating::Hard);
  auto verify = c.refreshCurrent();
  CHECK(verify && verify->kind == AsyncOpKind::FetchCard);
  CHECK(c.completeLesson(verify->seq, {}, &card));
  CHECK(c.cardFlipped() && c.draftRating() == CardRating::Hard && !c.offline());
  auto submit = c.rateCard(CardRating::Hard);
  CHECK(submit && submit->kind == AsyncOpKind::SubmitCardReview);
  std::optional<AsyncRequestSpec> follow;
  CHECK(c.completeWrite(submit->seq, {ErrorKind::NetworkUncertain, 0, "lost"}, nullptr, follow));
  verify = c.refreshCurrent();
  CHECK(c.completeLesson(verify->seq, down, nullptr));
  CHECK(c.writeUncertain() && !c.offline() && !c.rateCard(CardRating::Hard));

  auto expired = prepare(quiz);
  expired.updateCacheClock(600100, true);
  CHECK(!expired.currentQuestion() && !expired.offline() && !expired.chooseOption(0));
  auto midnight = prepare(card);
  midnight.updateCacheClock(500, false);
  CHECK(!midnight.currentCard() && !midnight.offline());
  auto changed = prepare(quiz);
  verify = changed.selectSubject("english");
  CHECK(changed.completeLesson(verify->seq, down, nullptr));
  CHECK(!changed.currentQuestion() && !changed.offline());
  auto revoked = prepare(card);
  verify = revoked.refreshCurrent();
  CHECK(revoked.completeLesson(verify->seq, {ErrorKind::Unauthorized, 403, "revoked"}, nullptr));
  CHECK(!revoked.offline() && !revoked.summary() && !revoked.currentCard());
}

void TestFamilyRoster() {
  const std::string roster = R"({"students":[
    {"student":"demo_7","name":"A","grade":"grade7"},
    {"student":"other","name":"B","grade":"grade7"},
    {"student":"third","name":"C","grade":"grade8"},
    {"student":"fourth","name":"D","grade":"grade9"}]})";
  StudentRoster list;
  CHECK(DecodeStudentsResponse(roster, list) && list.size() == 4);
  CHECK(!DecodeStudentsResponse(R"({"students":[]})", list));
  CHECK(!DecodeStudentsResponse(R"({"students":[{"student":"x&demo=8","name":"X","grade":"grade8"}]})", list));
  auto duplicate = roster;
  duplicate.replace(duplicate.find("other"), 5, "demo_7");
  CHECK(!DecodeStudentsResponse(duplicate, list));
  ScriptedTransport transport;
  AcceleratorClient client(transport, "https://127.0.0.1:8744",
                           AcceleratorClient::FamilyBackendRoutePrefix("child-1"));
  client.setBearerToken("test-only");
  std::string payload = fixtures::kTodaySummaryV1;
  payload.insert(payload.find('{') + 1, "\"familyRoster\":true,");
  transport.queue.push_back({true, 200, payload});
  transport.queue.push_back({true, 200, roster});
  SummarySnapshot snap;
  CHECK(client.fetchToday(snap).ok());
  CHECK(transport.calls.back().url.find("/students") != std::string::npos);
  AcceleratorSession session;
  auto first = session.openToday();
  CHECK(session.completeToday(first->seq, {}, &snap));
  auto late = session.pollBackgroundSummary();
  CHECK(late && late->student == "demo_7");
  session.showStudents();
  CHECK(!session.openCards("") && !session.pollBackgroundSummary());
  session.nextStudents();
  CHECK(session.studentOffset() == 3 && !session.selectStudent(1));
  session.nextStudents();
  auto second = session.selectStudent(1);
  CHECK(second && second->student == "other" && !session.summary());
  CHECK(!session.completeToday(late->seq, {}, &snap));
  client.setStudent("other");
  transport.queue.push_back({true, 200, payload});
  CHECK(client.fetchToday(snap).error == ErrorKind::Protocol);
  CHECK(transport.calls.back().url.find("today?student=other") != std::string::npos);
  payload.replace(payload.find("demo_7"), 6, "other");
  transport.queue.push_back({true, 200, payload});
  transport.queue.push_back({true, 200, roster});
  CHECK(client.fetchToday(snap).ok() && snap.student == "other");
  CHECK(session.completeToday(second->seq, {}, &snap));
  LessonResponse lesson;
  transport.queue.push_back({true, 200, fixtures::kCardMathBeishida});
  CHECK(client.fetchCard("math", lesson).error == ErrorKind::Protocol);
  CHECK(transport.calls.back().url.find("cards?subject=math&student=other") != std::string::npos);
  WriteResponse receipt;
  const auto count = transport.calls.size();
  CHECK(client.submitAnswer({"demo_7", 12, "2026-12-26"}, "q", 1, receipt).http_status == 409);
  CHECK(transport.calls.size() == count);
  transport.queue.push_back({true, 403, "{}"});
  CHECK(client.submitAnswer(snap.version(), "q", 1, receipt).http_status == 403);
  CHECK(transport.calls.back().url.find("answers?student=other") != std::string::npos);
  CHECK(transport.calls.back().body.find("\"student\":\"other\"") != std::string::npos);
  auto poll = session.pollBackgroundSummary();
  CHECK(session.completeToday(poll->seq, {ErrorKind::Unauthorized, 403, "revoked"}, nullptr));
  CHECK(!session.summary() && session.students().empty() && !session.openQuestions(""));
  auto retry = session.refreshCurrent();
  CHECK(retry && retry->roster_only && retry->student.empty());
  client.setStudent("");
  transport.queue.push_back({true, 200, roster});
  CHECK(client.fetchToday(snap, true).ok());
  CHECK(session.completeToday(retry->seq, {}, &snap));
  CHECK(session.choosingStudent() && !session.summary());
  CHECK(session.selectStudent(0)->student == "demo_7");
}

// Consume the opt-in Python integration test's synthetic responses, without
// giving this executable any URL, credentials, or access to a family store.
int VerifyFamilyWire(int choice) {
  ScriptedTransport wire;
  std::string line;
  while (std::getline(std::cin, line)) wire.queue.push_back({true, 200, line});
  if (wire.queue.size() != 12) return 2;
  AcceleratorClient client(wire, "https://127.0.0.1:8744",
                           AcceleratorClient::FamilyBackendRoutePrefix("child-1"));
  client.setBearerToken("fixture");
  SummarySnapshot initial;
  CHECK(client.fetchToday(initial).ok());
  CHECK(initial.family_roster && initial.students.size() == 2);
  AcceleratorSession session;
  auto req = session.openToday();
  CHECK(session.completeToday(req->seq, {}, &initial));
  session.showStudents();
  if (g_fail) return 1;
  auto selected = session.selectStudent(initial.students.front().id == initial.student ? 1 : 0);
  if (!selected || selected->student == initial.student) return 1;
  client.setStudent(selected->student);
  SummarySnapshot other;
  CHECK(client.fetchToday(other).ok());
  CHECK(session.completeToday(selected->seq, {}, &other));
  LessonResponse card, quiz, review;
  WriteResponse saved, answer, pending;
  auto cards = session.openCards("");
  CHECK(cards && cards->student == other.student);
  CHECK(client.fetchCard("", card).ok() && card.card);
  CHECK(session.completeLesson(cards->seq, {}, &card));
  if (!card.card) return 1;
  client.setNextSubject("");
  CHECK(client.submitCardReview(card.summary.version(), card.card->id, CardRating::Good, saved).ok());
  // The server already accepted the card. Drop its acknowledgement at the
  // session boundary, then fail one read and recover the authoritative state.
  if (!session.flipCard()) return 1;
  auto rating = session.rateCard(CardRating::Good);
  if (!rating || rating->student != other.student) return 1;
  std::optional<AsyncRequestSpec> follow;
  CHECK(session.completeWrite(rating->seq, {ErrorKind::NetworkUncertain, 0, "lost"},
                              nullptr, follow));
  CHECK(!follow && session.writeUncertain() && !session.rateCard(CardRating::Good));
  auto retry = session.openToday();
  CHECK(retry && retry->student == other.student);
  CHECK(session.completeToday(retry->seq, {ErrorKind::Network, 0, "offline"}, nullptr));
  session.showStudents();
  CHECK(session.writeUncertain() && !session.choosingStudent() && !session.selectStudent(0));
  auto confirm = session.refreshCurrent();
  CHECK(confirm && confirm->kind == AsyncOpKind::FetchToday && confirm->student == other.student);
  SummarySnapshot recovered;
  CHECK(client.fetchToday(recovered).ok());
  CHECK(session.completeToday(confirm->seq, {}, &recovered));
  CHECK(!session.writeUncertain() && recovered.revision == saved.summary.revision &&
        recovered.earned == saved.summary.earned && recovered.student == other.student);
  int writes = 0;
  for (const auto& call : wire.calls) if (call.method == "POST") ++writes;
  CHECK(writes == 1);
  CHECK(client.fetchQuestion("", quiz).ok() && quiz.question);
  if (!quiz.question) return 1;
  CHECK(client.submitAnswer(quiz.summary.version(), quiz.question->id, choice, answer).ok());
  CHECK(client.fetchCard("mistakes-0", review).ok() && review.card);
  CHECK(client.submitCheckin(review.summary.version(), "math", MathCheckinMode::Hard, pending).ok());
  CHECK(wire.queue.empty() && pending.summary.student == other.student);
  return g_fail ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--family-wire") return VerifyFamilyWire(std::stoi(argv[2]));
  TestReviewReadAhead();
  TestOfflineFamilyLesson();
  TestFamilyRoster();
  TestBundledNextItem();
  TestTextAndFormulaFormatting();
  TestCodecBoundariesAndOptions();
  TestClientSecurityAndErrorClassification();
  TestSessionConcurrencyLatePacketsCrossDayAndDroppedWrites();
  if (g_fail == 0) {
    std::printf("accelerator_tests: all PASS\n");
    return 0;
  }
  std::printf("accelerator_tests: %d FAILURES\n", g_fail);
  return 1;
}
