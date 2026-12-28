// V6 Learning Accelerator v1 online protocol data types (portable C++17).
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace claw4::accelerator {

enum class ErrorKind : uint8_t {
  None = 0,
  Unauthorized,      // HTTP 401 / 403: unbound or invalid credentials
  NotFound,          // HTTP 404: endpoint or learner profile missing
  Conflict,          // HTTP 409: revision, student, or study day mismatch
  Rejected,          // HTTP 400 / 413 / 422: out-of-scope, invalid, or already submitted
  Network,           // Transport error on read (safe to retry/refresh)
  NetworkUncertain,  // POST had no trustworthy receipt (must refresh)
  Server,            // HTTP 5xx / 502 upstream unavailable
  Protocol,          // Malformed JSON or contract violation
};

enum class CardRating : uint8_t {
  Again = 0,
  Hard,
  Good,
  Easy,
};

enum class OfflineStatus : uint8_t {
  None = 0,
  Pending,
  Confirmed,
  Returned,
};

enum class MathCheckinMode : uint8_t {
  None = 0,
  Normal,
  Hard,
};

struct ItemVersion {
  std::string student;
  int64_t revision = -1;
  std::string today;

  bool valid() const {
    return !student.empty() && revision >= 0 && today.size() == 10;
  }
};

struct OfflineTaskEntry {
  OfflineStatus status = OfflineStatus::None;
  MathCheckinMode mode = MathCheckinMode::None;
};

struct OfflineTaskSpec {
  std::string id;      // "chinese" | "english" | "math"
  std::string label;   // e.g. "语文阅读"
  std::string target;  // e.g. "1 篇"
};

struct DailyCounts {
  int questions = 0;
  int cards = 0;
  std::map<std::string, OfflineTaskEntry> offline;
};

struct DailyGoals {
  int questions = 20;
  int cards = 15;
};

struct StudentProfile {
  std::string id, name, grade;
};
using StudentRoster = std::vector<StudentProfile>;

struct SummarySnapshot {
  bool family_roster = false;
  StudentRoster students;
  int demo_grade = 0;  // Only advertised by the isolated synthetic gateway.
  std::string student;
  std::string name;
  std::string grade;        // "grade7" | "grade8" | "grade9"
  std::string semester_key; // e.g. "7-1", "8-2"
  std::string today;        // YYYY-MM-DD (Asia/Shanghai)
  int64_t revision = 0;
  DailyCounts counts;
  DailyGoals goals;
  std::vector<OfflineTaskSpec> offline;
  int available_coins = 0;
  int earned = 0;
  bool checked_today = false;
  int streak = 0;
  std::string month_days;  // Server calendar for today, one 0/1 per day; empty on older servers.
  int task_count = 5;
  int completed_core_count = 0;

  ItemVersion version() const { return {student, revision, today}; }
};

struct SubjectOption {
  std::string id;
  std::string name;
};

struct CourseLocation {
  std::string term;
  std::string edition;
  std::string unit;
  std::string topic;
  std::string name;
};

struct CardIntervals {
  std::string again;
  std::string hard;
  std::string good;
  std::string easy;
};

struct FlashcardItem {
  std::string id;
  std::string grade;
  std::string subject;
  std::string tag;
  CourseLocation course;
  std::string front;
  std::string back;
  bool review = false;
  CardIntervals intervals;

  // Derived display fields populated by FormatAcceleratorText.
  std::string display_front;
  std::string display_back;
  bool formula_unsupported = false;
};

struct QuestionItem {
  std::string id;
  std::string grade;
  std::string subject;
  std::string chapter;
  CourseLocation course;
  std::string stem;
  std::vector<std::string> options;  // 2..4 options

  // Derived display fields populated by FormatAcceleratorText.
  std::string display_stem;
  std::vector<std::string> display_options;
  bool formula_unsupported = false;
};

struct AnswerResult {
  bool correct = false;
  int answer = 0;  // 0-indexed
  std::string explanation;
  std::string display_explanation;
};

struct LessonResponse {
  SummarySnapshot summary;
  std::vector<SubjectOption> subjects;
  std::optional<FlashcardItem> card;
  std::optional<QuestionItem> question;
};

struct WriteResponse {
  SummarySnapshot summary;
  std::optional<AnswerResult> result;
  std::shared_ptr<LessonResponse> next{};
  std::string next_subject{};
};

struct ApiOutcome {
  ErrorKind error = ErrorKind::None;
  int http_status = 0;
  std::string message;

  bool ok() const { return error == ErrorKind::None; }
};

const char* RatingWireName(CardRating rating);
const char* MathModeWireName(MathCheckinMode mode);
std::string FormatGradeSemesterLabel(const std::string& grade,
                                     const std::string& semester_key);

}  // namespace claw4::accelerator
