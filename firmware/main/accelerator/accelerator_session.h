// V6 Learning Accelerator 720x720 touch interaction state machine (portable C++17).
//
// Owns all non-blocking UI & async request lifecycle rules from Issue #1:
//  1) Four sub-views inside the Learning entry: Today, Cards, Questions, Checkin.
//  2) Single-flight interaction guard (`busy`): prevents double-clicks and
//     concurrent submissions.
//  3) Monotonic request sequence (`request_seq`): late responses arriving after
//     the user navigated away or switched subject are discarded safely.
//  4) Frozen item version (`item_version`): each fetched card/question retains
//     its own `{student, revision, today}`. A background summary refresh never
//     overwrites the version of an unsubmitted card/question.
//  5) Uncertain write lock (`write_uncertain`): if a POST write times out or
//     drops its response (`ErrorKind::NetworkUncertain`), the UI keeps the
//     current screen, displays a verification prompt, and FORBIDS automatically
//     re-submitting the old write under a newly fetched revision.
//  6) Alarm preemption safety (`alarm_active`): while an alarm is ringing,
//     touches are ignored and current card flip / selected option / summary
//     state is preserved intact until the alarm is dismissed.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "accelerator/accelerator_types.h"

namespace claw4::accelerator {

enum class ScreenMode : uint8_t {
  Today = 0,
  Cards,
  Questions,
  Checkin,
  Month,
};

enum class AsyncOpKind : uint8_t {
  None = 0,
  FetchToday,
  FetchCard,
  FetchQuestion,
  SubmitCardReview,
  SubmitAnswer,
  SubmitCheckin,
};

struct AsyncRequestSpec {
  uint64_t seq = 0;
  AsyncOpKind kind = AsyncOpKind::None;
  bool background = false;
  std::string subject;
  ItemVersion version;
  std::string item_id;
  CardRating rating = CardRating::Good;
  int choice = -1;
  MathCheckinMode math_mode = MathCheckinMode::None;
  int demo_grade = 0;
  std::string student;
  bool roster_only = false;
};

class AcceleratorSession {
 public:
  AcceleratorSession() = default;

  ScreenMode mode() const { return mode_; }
  bool busy() const { return busy_; }
  bool activeRead() const {
    return active_op_ == AsyncOpKind::FetchToday ||
           active_op_ == AsyncOpKind::FetchCard ||
           active_op_ == AsyncOpKind::FetchQuestion;
  }
  bool alarmActive() const { return alarm_active_; }
  bool configured() const { return configured_; }
  bool writeUncertain() const { return write_uncertain_; }
  ErrorKind errorKind() const { return error_kind_; }
  const std::string& errorMessage() const { return error_message_; }
  const std::string& subjectFilter() const { return subject_filter_; }

  const std::optional<SummarySnapshot>& summary() const { return summary_; }
  const std::vector<SubjectOption>& subjects() const { return subjects_; }
  const std::optional<FlashcardItem>& currentCard() const { return card_; }
  const std::optional<QuestionItem>& currentQuestion() const { return question_; }
  const std::optional<AnswerResult>& answerResult() const { return answer_result_; }
  const ItemVersion& activeItemVersion() const { return item_version_; }

  bool cardFlipped() const { return card_flipped_; }
  std::optional<int> selectedChoice() const { return selected_choice_; }
  const std::string& pendingCheckinTaskId() const { return checkin_dialog_task_; }

  // Single-lesson RAM cache. The board supplies a monotonic clock and
  // independently verifies the study date against trusted local time.
  void updateCacheClock(int64_t now_ms, bool date_valid);
  bool offline() const { return offline_; }
  std::optional<CardRating> draftRating() const { return draft_rating_; }
  void setConfigured(bool configured);
  void setAlarmActive(bool ringing);

  // Navigation & local UI interactions (non-network or starts an AsyncRequestSpec).
  std::optional<AsyncRequestSpec> openToday();
  std::optional<AsyncRequestSpec> goBack();
  const StudentRoster& students() const { return students_; }
  bool choosingStudent() const { return choosing_student_; }
  std::size_t studentOffset() const { return student_offset_; }
  void showStudents();
  void nextStudents();
  std::optional<AsyncRequestSpec> selectStudent(std::size_t row);
  std::optional<AsyncRequestSpec> selectDemo(int grade);
  std::optional<AsyncRequestSpec> openCards(const std::string& subject = "");
  std::optional<AsyncRequestSpec> openQuestions(const std::string& subject = "");
  std::optional<AsyncRequestSpec> openCheckin();
  void openMonth();
  std::optional<AsyncRequestSpec> refreshCurrent();
  // Periodic 30s background poll (only allowed on Today or Checkin when idle,
  // no dialog open, no uncertain write, and never overwrites active card/question version).
  std::optional<AsyncRequestSpec> pollBackgroundSummary();

  std::optional<AsyncRequestSpec> selectSubject(const std::string& subject);
  bool reviewingMistakes() const { return mode_ == ScreenMode::Cards && subject_filter_.rfind("mistakes-", 0) == 0; }
  std::optional<AsyncRequestSpec> openReview(bool advance);
  std::optional<AsyncRequestSpec> prefetchReview();
  bool reviewHit() const { return review_hit_; }
  bool flipCard();
  std::optional<AsyncRequestSpec> rateCard(CardRating rating);

  bool chooseOption(int index);
  std::optional<AsyncRequestSpec> submitOrNextQuestion();

  bool promptCheckin(const std::string& task_id);
  void cancelCheckinPrompt();
  std::optional<AsyncRequestSpec> confirmCheckin(
      MathCheckinMode mode = MathCheckinMode::None);

  // Async completion handlers (must pass the `seq` from `AsyncRequestSpec`).
  // Returns false if the response was stale/superseded and ignored.
  bool completeToday(uint64_t seq, const ApiOutcome& outcome,
                     const SummarySnapshot* snapshot);
  bool completeLesson(uint64_t seq, const ApiOutcome& outcome,
                      const LessonResponse* lesson);
  bool completeWrite(uint64_t seq, const ApiOutcome& outcome,
                     const WriteResponse* write_res,
                     std::optional<AsyncRequestSpec>& follow_up);

 private:
  AsyncRequestSpec IssueRequest(AsyncOpKind kind, bool background = false);
  void ClearError();
  void ApplyFailure(const ApiOutcome& outcome);

  bool configured_ = true;
  bool alarm_active_ = false;
  ScreenMode mode_ = ScreenMode::Today;
  bool busy_ = false;
  uint64_t next_seq_ = 1;
  uint64_t active_seq_ = 0;
  uint64_t background_seq_ = 0;
  AsyncOpKind active_op_ = AsyncOpKind::None;

  bool from_checkin_ = false;
  unsigned review_index_ = 0;
  unsigned review_target_ = 0;
  uint64_t review_seq_ = 0;
  int64_t review_deadline_ = 0;
  bool review_hit_ = false;
  std::shared_ptr<LessonResponse> next_review_;
  void DropReview();
  void ClearCache();
  bool CacheMatches(const SummarySnapshot& summary) const;
  void Remember(const LessonResponse& lesson);
  std::shared_ptr<LessonResponse> cached_;
  std::string cache_filter_;
  int64_t cache_clock_ = 0;
  int64_t cache_deadline_ = 0;
  bool date_valid_ = false;
  bool offline_ = false;
  std::optional<int> draft_choice_;
  std::optional<CardRating> draft_rating_;
  void ClearProfile();
  void AcceptToday(const SummarySnapshot& snapshot);
  StudentRoster students_;
  std::string student_;
  bool choosing_student_ = false;
  bool require_selection_ = false;
  std::size_t student_offset_ = 0;
  int demo_grade_ = 0;
  std::string subject_filter_;
  std::optional<SummarySnapshot> summary_;
  std::vector<SubjectOption> subjects_;
  std::optional<FlashcardItem> card_;
  std::optional<QuestionItem> question_;
  std::optional<AnswerResult> answer_result_;
  std::shared_ptr<LessonResponse> next_question_;
  ItemVersion item_version_;

  bool card_flipped_ = false;
  std::optional<int> selected_choice_;
  std::string checkin_dialog_task_;

  bool write_uncertain_ = false;
  ErrorKind error_kind_ = ErrorKind::None;
  std::string error_message_;
};

}  // namespace claw4::accelerator
