#include "accelerator/accelerator_session.h"

#include <utility>

namespace claw4::accelerator {

void AcceleratorSession::DropReview() {
  review_seq_ = 0;
  next_review_.reset();
  review_hit_ = false;
}

void AcceleratorSession::ClearCache() {
  DropReview();
  cached_.reset();
  draft_choice_.reset();
  draft_rating_.reset();
  cache_filter_.clear();
  offline_ = false;
}

void AcceleratorSession::updateCacheClock(int64_t now_ms, bool date_valid) {
  if (!date_valid || now_ms < cache_clock_ || now_ms >= review_deadline_) DropReview();
  date_valid_ = date_valid;
  if (cached_ && (!date_valid || now_ms < cache_clock_ || now_ms >= cache_deadline_)) {
    if (offline_) {
      card_.reset();
      question_.reset();
      selected_choice_.reset();
      item_version_ = {};
      ApplyFailure({ErrorKind::Network, 0, "缓存已过期，请联网刷新"});
    }
    ClearCache();
  }
  cache_clock_ = now_ms;
}

bool AcceleratorSession::CacheMatches(const SummarySnapshot& s) const {
  if (!cached_ || !date_valid_ || student_.empty() || student_ != s.student ||
      cache_clock_ >= cache_deadline_) return false;
  const auto& v = cached_->summary;
  return v.student == s.student && v.revision == s.revision && v.today == s.today &&
         v.grade == s.grade && v.semester_key == s.semester_key;
}

void AcceleratorSession::Remember(const LessonResponse& lesson) {
  if (student_.empty() || !date_valid_ || lesson.summary.student != student_ ||
      reviewingMistakes() || (!lesson.card && !lesson.question)) {
    ClearCache();
    return;
  }
  // A new version or a changed option order invalidates the draft.
  const bool same = CacheMatches(lesson.summary) && cache_filter_ == subject_filter_;
  if (!same || !lesson.question || !cached_->question ||
      lesson.question->id != cached_->question->id ||
      lesson.question->stem != cached_->question->stem ||
      lesson.question->options != cached_->question->options) draft_choice_.reset();
  if (!same || !lesson.card || !cached_->card ||
      lesson.card->id != cached_->card->id || lesson.card->front != cached_->card->front ||
      lesson.card->back != cached_->card->back) draft_rating_.reset();
  cached_ = std::make_shared<LessonResponse>(lesson);
  cache_filter_ = subject_filter_;
  cache_deadline_ = cache_clock_ + 600'000;
  offline_ = false;
}

void AcceleratorSession::setConfigured(bool configured) {
  configured_ = configured;
  if (!configured_) {
    ClearProfile();
    busy_ = false;
    active_seq_ = 0;
    background_seq_ = 0;
    active_op_ = AsyncOpKind::None;
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
  }
}

void AcceleratorSession::setAlarmActive(bool ringing) {
  alarm_active_ = ringing;
  // Note: deliberately preserves mode_, card_, card_flipped_, question_,
  // selected_choice_, answer_result_, and item_version_ so dismissing the alarm
  // restores the exact study context without re-submitting anything.
}

AsyncRequestSpec AcceleratorSession::IssueRequest(AsyncOpKind kind,
                                                  bool background) {
  if (!background) {
    DropReview();
    next_question_.reset();
    offline_ = false;
  }
  AsyncRequestSpec spec;
  spec.seq = next_seq_++;
  spec.kind = kind;
  spec.background = background;
  spec.subject = subject_filter_;
  spec.demo_grade = demo_grade_;
  spec.student = student_;
  spec.roster_only = require_selection_;
  if (background) {
    background_seq_ = spec.seq;
  } else {
    busy_ = true;
    active_seq_ = spec.seq;
    active_op_ = kind;
    // Invalidate any in-flight background poll so it cannot race foreground work.
    background_seq_ = 0;
    // Refresh in flight is not evidence of a successful read.
    if (!write_uncertain_) ClearError();
  }
  return spec;
}

void AcceleratorSession::ClearError() {
  error_kind_ = ErrorKind::None;
  error_message_.clear();
  write_uncertain_ = false;
}

void AcceleratorSession::ApplyFailure(const ApiOutcome& outcome) {
  if (outcome.error != ErrorKind::Network && outcome.error != ErrorKind::NetworkUncertain)
    ClearCache();
  if (outcome.error == ErrorKind::Unauthorized) {
    const bool family = !student_.empty() || require_selection_ ||
                        (!demo_grade_ && outcome.http_status == 403);
    ClearProfile();
    require_selection_ = family;
  }
  if (write_uncertain_) return;  // Failed refresh: retain the verification prompt.
  if (outcome.error == ErrorKind::Conflict) {
    item_version_ = {};
    selected_choice_.reset();
    checkin_dialog_task_.clear();
    next_question_.reset();
  }
  error_kind_ = outcome.error;
  error_message_ = outcome.message;
  write_uncertain_ = (outcome.error == ErrorKind::NetworkUncertain);
}

void AcceleratorSession::ClearProfile() {
  ClearCache();
  // Preserve the sequence counter so a late response cannot match a new child.
  active_seq_ = background_seq_ = 0;
  busy_ = false;
  active_op_ = AsyncOpKind::None;
  mode_ = ScreenMode::Today;
  student_.clear();
  students_.clear();
  choosing_student_ = require_selection_ = false;
  student_offset_ = review_index_ = 0;
  demo_grade_ = 0;
  subject_filter_.clear();
  subjects_.clear();
  summary_.reset();
  next_question_.reset();
  answer_result_.reset();
  selected_choice_.reset();
  question_.reset();
  card_.reset();
  card_flipped_ = from_checkin_ = false;
  item_version_ = {};
  checkin_dialog_task_.clear();
  ClearError();
}

void AcceleratorSession::AcceptToday(const SummarySnapshot& snapshot) {
  if (!CacheMatches(snapshot)) ClearCache();
  offline_ = false;
  if (snapshot.family_roster) {
    students_ = snapshot.students;
    if (require_selection_) {
      choosing_student_ = true;
      student_offset_ = 0;
      return;
    }
    student_ = snapshot.student;
  }
  summary_ = snapshot;
}

void AcceleratorSession::showStudents() {
  if (offline_ || mode_ != ScreenMode::Today || busy_ || alarm_active_ || write_uncertain_ ||
      students_.empty() || error_kind_ != ErrorKind::None) return;
  background_seq_ = 0;
  choosing_student_ = true;
  student_offset_ = 0;
}

void AcceleratorSession::nextStudents() {
  if (choosing_student_ && !busy_ && !alarm_active_) {
    student_offset_ += 3;
    if (student_offset_ >= students_.size()) student_offset_ = 0;
  }
}

std::optional<AsyncRequestSpec> AcceleratorSession::selectStudent(std::size_t row) {
  if (!configured_ || alarm_active_ || busy_ || write_uncertain_ || !choosing_student_ ||
      row >= 3 || student_offset_ + row >= students_.size()) return std::nullopt;
  auto target = students_[student_offset_ + row].id;
  ClearProfile();
  student_ = std::move(target);
  return openToday();
}

std::optional<AsyncRequestSpec> AcceleratorSession::selectDemo(int grade) {
  if (!configured_ || alarm_active_ || busy_ || write_uncertain_ ||
      mode_ != ScreenMode::Today || !summary_ || !summary_->demo_grade ||
      grade < 7 || grade > 9 || grade == summary_->demo_grade) return std::nullopt;
  demo_grade_ = grade;
  summary_.reset();
  subject_filter_.clear();
  subjects_.clear();
  return openToday();
}

std::optional<AsyncRequestSpec> AcceleratorSession::goBack() {
  if (mode_ == ScreenMode::Month && !alarm_active_) {
    mode_ = ScreenMode::Today;
    return std::nullopt;
  }
  const bool tasks = from_checkin_ && (mode_ == ScreenMode::Questions || mode_ == ScreenMode::Cards);
  auto request = openToday();
  if (tasks && request) mode_ = ScreenMode::Checkin;
  return request;
}

std::optional<AsyncRequestSpec> AcceleratorSession::openToday() {
  if (alarm_active_) return std::nullopt;
  // Explicit back/home navigation supersedes any late in-flight request, EXCEPT
  // we do not allow bypassing an in-flight POST write while it is on the wire.
  if (busy_ && !activeRead()) {
    return std::nullopt;
  }
  choosing_student_ = false;
  if (reviewingMistakes()) subject_filter_.clear();
  mode_ = ScreenMode::Today;
  checkin_dialog_task_.clear();
  card_.reset();
  question_.reset();
  answer_result_.reset();
  selected_choice_.reset();
  card_flipped_ = false;
  item_version_ = {};
  if (!configured_) {
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
    return std::nullopt;
  }
  return IssueRequest(AsyncOpKind::FetchToday);
}

std::optional<AsyncRequestSpec> AcceleratorSession::openCards(
    const std::string& subject) {
  if (choosing_student_ || require_selection_) return std::nullopt;
  if (alarm_active_ || busy_) return std::nullopt;
  if (!configured_) {
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
    return std::nullopt;
  }
  if (mode_ != ScreenMode::Cards) from_checkin_ = mode_ == ScreenMode::Checkin;
  mode_ = ScreenMode::Cards;
  subject_filter_ = subject;
  checkin_dialog_task_.clear();
  card_.reset();
  question_.reset();
  answer_result_.reset();
  selected_choice_.reset();
  card_flipped_ = false;
  item_version_ = {};
  return IssueRequest(AsyncOpKind::FetchCard);
}

std::optional<AsyncRequestSpec> AcceleratorSession::openQuestions(
    const std::string& subject) {
  if (choosing_student_ || require_selection_) return std::nullopt;
  if (alarm_active_ || busy_) return std::nullopt;
  if (!configured_) {
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
    return std::nullopt;
  }
  if (mode_ != ScreenMode::Questions) from_checkin_ = mode_ == ScreenMode::Checkin;
  mode_ = ScreenMode::Questions;
  subject_filter_ = subject;
  checkin_dialog_task_.clear();
  card_.reset();
  question_.reset();
  answer_result_.reset();
  selected_choice_.reset();
  card_flipped_ = false;
  item_version_ = {};
  return IssueRequest(AsyncOpKind::FetchQuestion);
}

void AcceleratorSession::openMonth() {
  if (mode_ == ScreenMode::Today && !busy_ && !alarm_active_ && !choosing_student_ &&
      !require_selection_ && summary_ && error_kind_ == ErrorKind::None)
    mode_ = ScreenMode::Month;
}

std::optional<AsyncRequestSpec> AcceleratorSession::openCheckin() {
  if (choosing_student_ || require_selection_) return std::nullopt;
  if (alarm_active_ || busy_) return std::nullopt;
  if (!configured_) {
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
    return std::nullopt;
  }
  mode_ = ScreenMode::Checkin;
  checkin_dialog_task_.clear();
  card_.reset();
  question_.reset();
  answer_result_.reset();
  selected_choice_.reset();
  card_flipped_ = false;
  item_version_ = {};
  return IssueRequest(AsyncOpKind::FetchToday);
}

std::optional<AsyncRequestSpec> AcceleratorSession::refreshCurrent() {
  if (alarm_active_ || busy_) return std::nullopt;
  if (!configured_) {
    error_kind_ = ErrorKind::Unauthorized;
    error_message_ = "设备未绑定学习档案";
    return std::nullopt;
  }
  checkin_dialog_task_.clear();
  if (mode_ == ScreenMode::Cards) {
    card_.reset();
    card_flipped_ = false;
    item_version_ = {};
    return IssueRequest(AsyncOpKind::FetchCard);
  }
  if (mode_ == ScreenMode::Questions) {
    question_.reset();
    answer_result_.reset();
    selected_choice_.reset();
    item_version_ = {};
    return IssueRequest(AsyncOpKind::FetchQuestion);
  }
  return IssueRequest(AsyncOpKind::FetchToday);
}

std::optional<AsyncRequestSpec> AcceleratorSession::pollBackgroundSummary() {
  if (choosing_student_ || require_selection_ || alarm_active_ || busy_ || !configured_ || write_uncertain_ ||
      error_kind_ != ErrorKind::None || !checkin_dialog_task_.empty()) {
    return std::nullopt;
  }
  if (mode_ != ScreenMode::Today && mode_ != ScreenMode::Checkin) {
    // Never background-refresh on Cards/Questions where an unsubmitted item
    // holds a specific `{student, revision, today}`.
    return std::nullopt;
  }
  if (background_seq_ != 0 || review_seq_) return std::nullopt;
  return IssueRequest(AsyncOpKind::FetchToday, true);
}

std::optional<AsyncRequestSpec> AcceleratorSession::selectSubject(
    const std::string& subject) {
  if (alarm_active_ || busy_ || !configured_) return std::nullopt;
  if (mode_ == ScreenMode::Cards) {
    subject_filter_ = subject;
    card_.reset();
    card_flipped_ = false;
    item_version_ = {};
    return IssueRequest(AsyncOpKind::FetchCard);
  }
  if (mode_ == ScreenMode::Questions) {
    // Do not switch subject while showing answer explanation unless user acts,
    // or allow switching cleanly to fetch a new question in that subject.
    subject_filter_ = subject;
    question_.reset();
    answer_result_.reset();
    selected_choice_.reset();
    item_version_ = {};
    return IssueRequest(AsyncOpKind::FetchQuestion);
  }
  return std::nullopt;
}

std::optional<AsyncRequestSpec> AcceleratorSession::prefetchReview() {
  const bool first = mode_ == ScreenMode::Today;
  if ((!first && !reviewingMistakes()) || choosing_student_ || require_selection_ || offline_ ||
      busy_ || background_seq_ || alarm_active_ || write_uncertain_ || !date_valid_ ||
      error_kind_ != ErrorKind::None || !summary_ || student_.empty() || student_ != summary_->student ||
      (!first && (!card_ || card_->id != "mistake-" + std::to_string(review_index_) ||
                  review_index_ >= 999999)) || review_seq_ || next_review_) return std::nullopt;
  review_target_ = first ? 0 : review_index_+1;
  AsyncRequestSpec req;
  req.seq = review_seq_ = next_seq_++;
  req.kind = AsyncOpKind::FetchCard;
  req.background = true;
  req.student = student_;
  req.subject = "mistakes-" + std::to_string(review_target_);
  review_deadline_ = cache_clock_ + 60000;
  return req;
}

std::optional<AsyncRequestSpec> AcceleratorSession::openReview(bool advance) {
  review_hit_ = false;
  if (busy_ || !configured_ || alarm_active_ || write_uncertain_) return std::nullopt;
  if (advance && (!reviewingMistakes() || !card_ || (!card_flipped_ && !card_->formula_unsupported)))
    return std::nullopt;
  review_index_ = advance ? review_index_ + 1 : 0;
  const auto subject = "mistakes-" + std::to_string(review_index_);
  if (review_index_ == review_target_ && !choosing_student_ && !require_selection_ &&
      date_valid_ && summary_ && cache_clock_ < review_deadline_) {
    if (next_review_) {
      const auto& s = next_review_->summary;
      if (s.student == student_ && s.student == summary_->student && s.today == summary_->today &&
          s.revision == summary_->revision && s.grade == summary_->grade &&
          s.semester_key == summary_->semester_key) {
        // Reuse normal lesson transitions, including draft and filter cleanup.
        auto cached = std::move(next_review_);
        const auto req = openCards(subject);
        if (!req || !completeLesson(req->seq, {}, cached.get())) return std::nullopt;
        review_hit_ = true;
        return prefetchReview();
      }
    } else if (review_seq_) {
      // The read is already queued. Promote it instead of issuing a duplicate GET.
      const auto seq = review_seq_;
      if (openCards(subject)) active_seq_ = seq;
      return std::nullopt;
    }
  }
  return openCards(subject);
}

bool AcceleratorSession::flipCard() {
  if (alarm_active_ || busy_ || write_uncertain_ || mode_ != ScreenMode::Cards ||
      !card_.has_value() || card_->formula_unsupported) {
    return false;
  }
  card_flipped_ = true;
  return true;
}

std::optional<AsyncRequestSpec> AcceleratorSession::rateCard(
    CardRating rating) {
  if (reviewingMistakes() || alarm_active_ || busy_ || write_uncertain_ || mode_ != ScreenMode::Cards ||
      !card_.has_value() || !card_flipped_ || card_->formula_unsupported ||
      !item_version_.valid()) {
    return std::nullopt;
  }
  if (CacheMatches(*summary_)) draft_rating_ = rating;
  if (offline_) return std::nullopt;
  auto spec = IssueRequest(AsyncOpKind::SubmitCardReview);
  spec.version = item_version_;
  spec.item_id = card_->id;
  spec.rating = rating;
  return spec;
}

bool AcceleratorSession::chooseOption(int index) {
  if (alarm_active_ || busy_ || write_uncertain_ ||
      mode_ != ScreenMode::Questions || !question_.has_value() ||
      answer_result_.has_value() || question_->formula_unsupported) {
    return false;
  }
  if (index < 0 ||
      static_cast<std::size_t>(index) >= question_->options.size()) {
    return false;
  }
  selected_choice_ = index;
  if (offline_) draft_choice_ = index;
  return true;
}

std::optional<AsyncRequestSpec> AcceleratorSession::submitOrNextQuestion() {
  if (alarm_active_ || busy_ || write_uncertain_ ||
      mode_ != ScreenMode::Questions || !question_.has_value()) {
    return std::nullopt;
  }
  // If answer explanation is already displayed (or formula was unsupported so
  // user tapped "换一题/刷新"), fetch the next question.
  if (answer_result_.has_value() || question_->formula_unsupported) {
    question_.reset();
    answer_result_.reset();
    selected_choice_.reset();
    item_version_ = {};
    if (next_question_) {
      Remember(*next_question_);
      question_ = next_question_->question;
      subjects_ = next_question_->subjects;
      item_version_ = next_question_->summary.version();
      next_question_.reset();
      return std::nullopt;
    }
    return IssueRequest(AsyncOpKind::FetchQuestion);
  }
  if (!selected_choice_.has_value() || !item_version_.valid()) {
    return std::nullopt;
  }
  if (offline_) return refreshCurrent();  // Always a GET; confirmation is a separate tap.
  if (CacheMatches(*summary_)) draft_choice_ = selected_choice_;
  auto spec = IssueRequest(AsyncOpKind::SubmitAnswer);
  spec.version = item_version_;
  spec.item_id = question_->id;
  spec.choice = *selected_choice_;
  return spec;
}

bool AcceleratorSession::promptCheckin(const std::string& task_id) {
  if (alarm_active_ || busy_ || write_uncertain_ ||
      mode_ != ScreenMode::Checkin || !summary_.has_value() ||
      summary_->task_count <= 2) {
    return false;
  }
  bool known = false;
  for (const auto& t : summary_->offline) {
    if (t.id == task_id) {
      known = true;
      break;
    }
  }
  if (!known) return false;

  const auto it = summary_->counts.offline.find(task_id);
  if (it != summary_->counts.offline.end() &&
      (it->second.status == OfflineStatus::Pending ||
       it->second.status == OfflineStatus::Confirmed)) {
    return false;
  }
  checkin_dialog_task_ = task_id;
  return true;
}

void AcceleratorSession::cancelCheckinPrompt() {
  if (alarm_active_ || busy_) return;
  checkin_dialog_task_.clear();
}

std::optional<AsyncRequestSpec> AcceleratorSession::confirmCheckin(
    MathCheckinMode mode) {
  if (alarm_active_ || busy_ || write_uncertain_ ||
      mode_ != ScreenMode::Checkin || checkin_dialog_task_.empty() ||
      !summary_.has_value()) {
    return std::nullopt;
  }
  if (checkin_dialog_task_ == "math") {
    if (mode != MathCheckinMode::Normal && mode != MathCheckinMode::Hard) {
      return std::nullopt;
    }
  } else if (mode != MathCheckinMode::None) {
    return std::nullopt;
  }

  auto spec = IssueRequest(AsyncOpKind::SubmitCheckin);
  spec.version = summary_->version();
  spec.item_id = checkin_dialog_task_;
  spec.math_mode = mode;
  return spec;
}

bool AcceleratorSession::completeToday(uint64_t seq, const ApiOutcome& outcome,
                                       const SummarySnapshot* snapshot) {
  if (seq == background_seq_ && background_seq_ != 0) {
    background_seq_ = 0;
    if (outcome.error == ErrorKind::Unauthorized) {
      ApplyFailure(outcome);
      return true;
    }
    // Background poll only updates summary when still on Today/Checkin and no
    // active foreground item holds an unsubmitted version.
    if ((mode_ == ScreenMode::Today || mode_ == ScreenMode::Checkin) &&
        !busy_ && !item_version_.valid() && outcome.ok() && snapshot) {
      AcceptToday(*snapshot);
    }
    return true;
  }

  if (!busy_ || seq != active_seq_ || active_op_ != AsyncOpKind::FetchToday) {
    return false;
  }
  busy_ = false;
  active_seq_ = 0;
  active_op_ = AsyncOpKind::None;

  if (outcome.error == ErrorKind::Network && !write_uncertain_ &&
      mode_ == ScreenMode::Today && summary_ && CacheMatches(*summary_)) {
    ClearError();
    offline_ = true;
    return true;
  }
  if (!outcome.ok() || !snapshot) {
    ApplyFailure(outcome.ok()
                     ? ApiOutcome{ErrorKind::Protocol, 0, "学习进度为空"}
                     : outcome);
    return true;
  }
  ClearError();
  AcceptToday(*snapshot);
  return true;
}

bool AcceleratorSession::completeLesson(uint64_t seq, const ApiOutcome& outcome,
                                        const LessonResponse* lesson) {
  if (seq && seq == review_seq_) {
    review_seq_ = 0;
    if (outcome.error == ErrorKind::Unauthorized) {
      ApplyFailure(outcome);
    } else if (outcome.ok() && lesson && !lesson->question && summary_ &&
               (reviewingMistakes() || mode_ == ScreenMode::Today) && !choosing_student_ &&
               date_valid_ && cache_clock_ < review_deadline_ &&
               lesson->summary.student == student_ && lesson->summary.today == summary_->today &&
               lesson->summary.revision == summary_->revision && lesson->summary.grade == summary_->grade &&
               lesson->summary.semester_key == summary_->semester_key &&
               (!lesson->card || (lesson->card->grade == summary_->grade && lesson->card->review &&
                lesson->card->id == "mistake-" + std::to_string(review_target_)))) {
      next_review_ = std::make_shared<LessonResponse>(*lesson);
    }
    return true;
  }
  if (!busy_ || seq != active_seq_ ||
      (active_op_ != AsyncOpKind::FetchCard &&
       active_op_ != AsyncOpKind::FetchQuestion)) {
    return false;
  }
  const auto op = active_op_;
  busy_ = false;
  active_seq_ = 0;
  active_op_ = AsyncOpKind::None;

  const bool fallback = outcome.error == ErrorKind::Network && !write_uncertain_ &&
      summary_ && CacheMatches(*summary_) && cache_filter_ == subject_filter_ &&
      ((op == AsyncOpKind::FetchCard && cached_->card) ||
       (op == AsyncOpKind::FetchQuestion && cached_->question));
  if (fallback) {
    lesson = cached_.get();
    offline_ = true;
  } else if (!outcome.ok() || !lesson) {
    ApplyFailure(outcome.ok() ? ApiOutcome{ErrorKind::Protocol, 0, "学习内容为空"}
                              : outcome);
    return true;
  }
  ClearError();
  if (!fallback) Remember(*lesson);
  summary_ = lesson->summary;
  subjects_ = lesson->subjects;
  card_flipped_ = false;
  selected_choice_.reset();
  answer_result_.reset();

  if (op == AsyncOpKind::FetchCard && mode_ == ScreenMode::Cards) {
    card_ = lesson->card;
    card_flipped_ = draft_rating_.has_value();
    question_.reset();
    item_version_ = card_.has_value() ? lesson->summary.version() : ItemVersion{};
  } else if (op == AsyncOpKind::FetchQuestion &&
             mode_ == ScreenMode::Questions) {
    question_ = lesson->question;
    selected_choice_ = draft_choice_;
    card_.reset();
    item_version_ =
        question_.has_value() ? lesson->summary.version() : ItemVersion{};
  }
  return true;
}

bool AcceleratorSession::completeWrite(
    uint64_t seq, const ApiOutcome& outcome, const WriteResponse* write_res,
    std::optional<AsyncRequestSpec>& follow_up) {
  follow_up.reset();
  if (!busy_ || seq != active_seq_ ||
      (active_op_ != AsyncOpKind::SubmitCardReview &&
       active_op_ != AsyncOpKind::SubmitAnswer &&
       active_op_ != AsyncOpKind::SubmitCheckin)) {
    return false;
  }
  const auto op = active_op_;
  busy_ = false;
  active_seq_ = 0;
  active_op_ = AsyncOpKind::None;

  if (!outcome.ok() || !write_res) {
    // IMPORTANT: Keep current card/question/checkin context on screen and NEVER
    // swap in a new revision to auto-replay. If `NetworkUncertain`, `write_uncertain_`
    // blocks further submit until the user explicitly refreshes to verify.
    ApplyFailure(outcome.ok() ? ApiOutcome{ErrorKind::NetworkUncertain, 0, "提交响应为空，请刷新核对"}
                              : outcome);
    return true;
  }

  ClearError();
  ClearCache();
  summary_ = write_res->summary;
  // Consume the item version immediately so the same revision can never be reused.
  item_version_ = {};

  const auto& next = write_res->next;
  const bool matching = next && write_res->next_subject == subject_filter_ &&
      next->summary.student == summary_->student && next->summary.revision == summary_->revision &&
      next->summary.today == summary_->today && next->summary.grade == summary_->grade;
  if (op == AsyncOpKind::SubmitCardReview) {
    if (matching && card_ && next->card && next->card->id != card_->id &&
        next->card->grade == summary_->grade && mode_ == ScreenMode::Cards) {
      Remember(*next);
      card_ = next->card;
      subjects_ = next->subjects;
      card_flipped_ = false;
      item_version_ = summary_->version();
      return true;
    }
    card_.reset();
    card_flipped_ = false;
    if (mode_ == ScreenMode::Cards) {
      // Contract: "收到成功响应再取下一张"
      follow_up = IssueRequest(AsyncOpKind::FetchCard);
    }
  } else if (op == AsyncOpKind::SubmitAnswer) {
    answer_result_ = write_res->result;
    if (matching && question_ && next->question && next->question->id != question_->id &&
        next->question->grade == summary_->grade && mode_ == ScreenMode::Questions)
      next_question_ = next;
  } else if (op == AsyncOpKind::SubmitCheckin) {
    checkin_dialog_task_.clear();
  }
  return true;
}

}  // namespace claw4::accelerator
