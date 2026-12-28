#include "accelerator/accelerator_codec.h"

#include <cctype>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <utility>
#include <vector>

#include "accelerator/accelerator_text.h"

namespace claw4::accelerator {
namespace {

struct JsonVal {
  enum class Kind { Null, Bool, Number, String, Object, Array };
  Kind kind = Kind::Null;
  bool boolean = false;
  int64_t number = 0;
  std::string string;
  std::map<std::string, JsonVal> object;
  std::vector<JsonVal> array;
};

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  bool Parse(JsonVal& out) {
    if (text_.empty() || text_.size() > kMaxAcceleratorJsonBytes) return false;
    SkipWs();
    if (!ParseValue(out, 0)) return false;
    SkipWs();
    return pos_ == text_.size();
  }

 private:
  void SkipWs() {
    while (pos_ < text_.size() &&
           std::isspace(static_cast<unsigned char>(text_[pos_]))) {
      ++pos_;
    }
  }

  bool Consume(char c) {
    if (pos_ >= text_.size() || text_[pos_] != c) return false;
    ++pos_;
    return true;
  }

  bool ParseValue(JsonVal& v, unsigned depth) {
    if (depth > 20) return false;
    SkipWs();
    if (pos_ >= text_.size()) return false;
    switch (text_[pos_]) {
      case '{':
        return ParseObject(v, depth + 1);
      case '[':
        return ParseArray(v, depth + 1);
      case '"':
        v.kind = JsonVal::Kind::String;
        return ParseString(v.string);
      case 't':
        if (text_.substr(pos_, 4) != "true") return false;
        pos_ += 4;
        v.kind = JsonVal::Kind::Bool;
        v.boolean = true;
        return true;
      case 'f':
        if (text_.substr(pos_, 5) != "false") return false;
        pos_ += 5;
        v.kind = JsonVal::Kind::Bool;
        v.boolean = false;
        return true;
      case 'n':
        if (text_.substr(pos_, 4) != "null") return false;
        pos_ += 4;
        v.kind = JsonVal::Kind::Null;
        return true;
      default:
        return ParseNumber(v);
    }
  }

  bool ParseObject(JsonVal& v, unsigned depth) {
    if (!Consume('{')) return false;
    v.kind = JsonVal::Kind::Object;
    v.object.clear();
    SkipWs();
    if (Consume('}')) return true;
    while (pos_ < text_.size()) {
      std::string key;
      if (!ParseString(key)) return false;
      SkipWs();
      if (!Consume(':')) return false;
      JsonVal child;
      if (!ParseValue(child, depth)) return false;
      v.object[std::move(key)] = std::move(child);
      SkipWs();
      if (Consume('}')) return true;
      if (!Consume(',')) return false;
      SkipWs();
    }
    return false;
  }

  bool ParseArray(JsonVal& v, unsigned depth) {
    if (!Consume('[')) return false;
    v.kind = JsonVal::Kind::Array;
    v.array.clear();
    SkipWs();
    if (Consume(']')) return true;
    while (pos_ < text_.size()) {
      JsonVal child;
      if (!ParseValue(child, depth)) return false;
      v.array.push_back(std::move(child));
      SkipWs();
      if (Consume(']')) return true;
      if (!Consume(',')) return false;
      SkipWs();
    }
    return false;
  }

  static void AppendUtf8(uint32_t cp, std::string& out) {
    if (cp <= 0x7Fu) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
      out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
      out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
      out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
      out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
      out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
      out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
      out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
      out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
      out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
  }

  bool ParseHex4(uint32_t& out) {
    if (pos_ + 4 > text_.size()) return false;
    uint32_t cp = 0;
    for (int i = 0; i < 4; ++i) {
      const char ch = text_[pos_++];
      cp <<= 4;
      if (ch >= '0' && ch <= '9') cp += static_cast<uint32_t>(ch - '0');
      else if (ch >= 'a' && ch <= 'f') cp += static_cast<uint32_t>(ch - 'a' + 10);
      else if (ch >= 'A' && ch <= 'F') cp += static_cast<uint32_t>(ch - 'A' + 10);
      else return false;
    }
    out = cp;
    return true;
  }

  bool ParseUnicodeEscape(std::string& out) {
    uint32_t cp = 0;
    if (!ParseHex4(cp)) return false;
    if (cp >= 0xD800u && cp <= 0xDBFFu) {
      if (pos_ + 2 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
        return false;
      }
      pos_ += 2;
      uint32_t low = 0;
      if (!ParseHex4(low) || low < 0xDC00u || low > 0xDFFFu) return false;
      cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
    } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
      return false;
    }
    AppendUtf8(cp, out);
    return true;
  }

  bool ParseString(std::string& out) {
    if (!Consume('"')) return false;
    out.clear();
    while (pos_ < text_.size()) {
      const unsigned char ch = static_cast<unsigned char>(text_[pos_++]);
      if (ch == '"') return true;
      if (ch < 0x20u) return false;
      if (ch != '\\') {
        out.push_back(static_cast<char>(ch));
        continue;
      }
      if (pos_ >= text_.size()) return false;
      const char esc = text_[pos_++];
      switch (esc) {
        case '"':
        case '\\':
        case '/':
          out.push_back(esc);
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u':
          if (!ParseUnicodeEscape(out)) return false;
          break;
        default:
          return false;
      }
    }
    return false;
  }

  bool ParseNumber(JsonVal& v) {
    const std::size_t start = pos_;
    if (pos_ < text_.size() && text_[pos_] == '-') ++pos_;
    const std::size_t digits = pos_;
    while (pos_ < text_.size() &&
           std::isdigit(static_cast<unsigned char>(text_[pos_]))) {
      ++pos_;
    }
    if (digits == pos_) return false;
    // Reject floating point / exponent for integer contract fields.
    if (pos_ < text_.size() &&
        (text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E')) {
      return false;
    }
    const char* begin = text_.data() + start;
    const char* end = text_.data() + pos_;
    const auto res = std::from_chars(begin, end, v.number);
    if (res.ec != std::errc{} || res.ptr != end) return false;
    v.kind = JsonVal::Kind::Number;
    return true;
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

const JsonVal* Field(const JsonVal& obj, const char* key) {
  if (obj.kind != JsonVal::Kind::Object) return nullptr;
  const auto it = obj.object.find(key);
  return it == obj.object.end() ? nullptr : &it->second;
}

bool StrField(const JsonVal& obj, const char* key, std::string& out,
              bool allow_empty = false, std::size_t max_len = 4096) {
  const auto* v = Field(obj, key);
  if (!v || v->kind != JsonVal::Kind::String) return false;
  if ((!allow_empty && v->string.empty()) || v->string.size() > max_len) return false;
  out = v->string;
  return true;
}

bool Int64Field(const JsonVal& obj, const char* key, int64_t& out,
                int64_t min_val = 0,
                int64_t max_val = std::numeric_limits<int64_t>::max()) {
  const auto* v = Field(obj, key);
  if (!v || v->kind != JsonVal::Kind::Number) return false;
  if (v->number < min_val || v->number > max_val) return false;
  out = v->number;
  return true;
}

bool IntField(const JsonVal& obj, const char* key, int& out, int min_val = 0,
              int max_val = 1'000'000) {
  int64_t n = 0;
  if (!Int64Field(obj, key, n, min_val, max_val)) return false;
  out = static_cast<int>(n);
  return true;
}

bool BoolField(const JsonVal& obj, const char* key, bool& out) {
  const auto* v = Field(obj, key);
  if (!v || v->kind != JsonVal::Kind::Bool) return false;
  out = v->boolean;
  return true;
}

bool IsIsoDate(const std::string& s) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  for (const std::size_t idx : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u}) {
    if (!std::isdigit(static_cast<unsigned char>(s[idx]))) return false;
  }
  return true;
}

bool IsValidGrade(const std::string& g) {
  return g == "grade7" || g == "grade8" || g == "grade9";
}

bool ParseCourse(const JsonVal& obj, CourseLocation& out) {
  return obj.kind == JsonVal::Kind::Object &&
         StrField(obj, "term", out.term, false, 16) &&
         StrField(obj, "edition", out.edition, false, 96) &&
         StrField(obj, "unit", out.unit, false, 160) &&
         StrField(obj, "topic", out.topic, false, 160) &&
         StrField(obj, "name", out.name, false, 240);
}

bool ParseSummaryRoot(const JsonVal& root, SummarySnapshot& out) {
  SummarySnapshot s;
  if (Field(root, "monthDays") &&
      (!StrField(root, "monthDays", s.month_days, false, 31) ||
       s.month_days.size() < 28 || s.month_days.find_first_not_of("01") != std::string::npos)) return false;
  if (Field(root, "demoGrade") && !IntField(root, "demoGrade", s.demo_grade, 7, 9)) return false;
  if (Field(root, "familyRoster") &&
      (!BoolField(root, "familyRoster", s.family_roster) || s.demo_grade)) return false;
  if (!StrField(root, "student", s.student, false, 128) ||
      !StrField(root, "name", s.name, false, 128) ||
      !StrField(root, "grade", s.grade, false, 16) || !IsValidGrade(s.grade) ||
      !StrField(root, "semesterKey", s.semester_key, false, 16) ||
      !StrField(root, "today", s.today, false, 16) || !IsIsoDate(s.today) ||
      !Int64Field(root, "revision", s.revision, 0) ||
      !IntField(root, "availableCoins", s.available_coins, 0) ||
      !IntField(root, "earned", s.earned, 0) ||
      !BoolField(root, "checkedToday", s.checked_today) ||
      !IntField(root, "streak", s.streak, 0) ||
      !IntField(root, "taskCount", s.task_count, 1, 32) ||
      !IntField(root, "completedCoreCount", s.completed_core_count, 0, 32)) {
    return false;
  }

  const auto* counts = Field(root, "counts");
  const auto* goals = Field(root, "goals");
  const auto* offline_specs = Field(root, "offline");
  if (!counts || counts->kind != JsonVal::Kind::Object ||
      !goals || goals->kind != JsonVal::Kind::Object ||
      !offline_specs || offline_specs->kind != JsonVal::Kind::Array) {
    return false;
  }
  if (!IntField(*counts, "questions", s.counts.questions, 0) ||
      !IntField(*counts, "cards", s.counts.cards, 0) ||
      !IntField(*goals, "questions", s.goals.questions, 1, 500) ||
      !IntField(*goals, "cards", s.goals.cards, 1, 500)) {
    return false;
  }

  const auto* offline_counts = Field(*counts, "offline");
  if (offline_counts && offline_counts->kind != JsonVal::Kind::Null) {
    if (offline_counts->kind != JsonVal::Kind::Object) return false;
    for (const auto& [task_id, val] : offline_counts->object) {
      if (val.kind == JsonVal::Kind::Null) continue;
      if (val.kind != JsonVal::Kind::Object) return false;
      std::string st;
      if (!StrField(val, "status", st, false, 32)) return false;
      OfflineTaskEntry entry;
      if (st == "pending") entry.status = OfflineStatus::Pending;
      else if (st == "confirmed") entry.status = OfflineStatus::Confirmed;
      else if (st == "returned") entry.status = OfflineStatus::Returned;
      else return false;

      if (const auto* m = Field(val, "mode"); m && m->kind != JsonVal::Kind::Null) {
        if (m->kind != JsonVal::Kind::String) return false;
        if (m->string == "normal") entry.mode = MathCheckinMode::Normal;
        else if (m->string == "hard") entry.mode = MathCheckinMode::Hard;
        else return false;
      }
      s.counts.offline[task_id] = entry;
    }
  }

  if (offline_specs->array.size() > 16) return false;
  for (const auto& item : offline_specs->array) {
    OfflineTaskSpec spec;
    if (!StrField(item, "id", spec.id, false, 32) ||
        !StrField(item, "label", spec.label, false, 96) ||
        !StrField(item, "target", spec.target, false, 128)) {
      return false;
    }
    s.offline.push_back(std::move(spec));
  }

  out = std::move(s);
  return true;
}

bool ParseSubjects(const JsonVal& root, std::vector<SubjectOption>& out) {
  const auto* subjects = Field(root, "subjects");
  if (!subjects || subjects->kind != JsonVal::Kind::Array ||
      subjects->array.size() > 32) {
    return false;
  }
  out.clear();
  for (const auto& item : subjects->array) {
    SubjectOption opt;
    if (!StrField(item, "id", opt.id, false, 32) ||
        !StrField(item, "name", opt.name, false, 64)) {
      return false;
    }
    out.push_back(std::move(opt));
  }
  return true;
}

bool ParseCard(const JsonVal& obj, FlashcardItem& out) {
  if (obj.kind != JsonVal::Kind::Object) return false;
  const auto* course = Field(obj, "course");
  const auto* intervals = Field(obj, "intervals");
  if (!course || !intervals || intervals->kind != JsonVal::Kind::Object) return false;

  FlashcardItem c;
  // Note: `tag` may be empty on custom cards, allow empty string up to 128 bytes.
  if (!StrField(obj, "id", c.id, false, 160) ||
      !StrField(obj, "grade", c.grade, false, 16) || !IsValidGrade(c.grade) ||
      !StrField(obj, "subject", c.subject, false, 64) ||
      !ParseCourse(*course, c.course) ||
      !StrField(obj, "front", c.front, false, 2048) ||
      !StrField(obj, "back", c.back, false, 4096) ||
      !BoolField(obj, "review", c.review) ||
      !StrField(*intervals, "again", c.intervals.again, false, 48) ||
      !StrField(*intervals, "hard", c.intervals.hard, false, 48) ||
      !StrField(*intervals, "good", c.intervals.good, false, 48) ||
      !StrField(*intervals, "easy", c.intervals.easy, false, 48)) {
    return false;
  }
  if (const auto* tag = Field(obj, "tag"); tag && tag->kind == JsonVal::Kind::String) {
    if (tag->string.size() > 128) return false;
    c.tag = tag->string;
  }

  const auto f_front = FormatAcceleratorText(c.front);
  const auto f_back = FormatAcceleratorText(c.back);
  c.display_front = f_front.text;
  c.display_back = f_back.text;
  c.formula_unsupported = f_front.unsupported_formula || f_back.unsupported_formula;
  out = std::move(c);
  return true;
}

bool ParseQuestion(const JsonVal& obj, QuestionItem& out) {
  if (obj.kind != JsonVal::Kind::Object) return false;
  // Before submission, GET /api/device/questions must NOT leak answer fields;
  // even if present we ignore unknown keys, and we validate required fields strictly.
  const auto* course = Field(obj, "course");
  const auto* options = Field(obj, "options");
  if (!course || !options || options->kind != JsonVal::Kind::Array) return false;
  if (options->array.size() < 2 || options->array.size() > 4) return false;

  QuestionItem q;
  if (!StrField(obj, "id", q.id, false, 160) ||
      !StrField(obj, "grade", q.grade, false, 16) || !IsValidGrade(q.grade) ||
      !StrField(obj, "subject", q.subject, false, 64) ||
      !StrField(obj, "chapter", q.chapter, false, 160) ||
      !ParseCourse(*course, q.course) ||
      !StrField(obj, "stem", q.stem, false, 2048)) {
    return false;
  }

  const auto f_stem = FormatAcceleratorText(q.stem);
  q.display_stem = f_stem.text;
  q.formula_unsupported = f_stem.unsupported_formula;
  for (const auto& opt : options->array) {
    if (opt.kind != JsonVal::Kind::String || opt.string.empty() ||
        opt.string.size() > 1024) {
      return false;
    }
    q.options.push_back(opt.string);
    const auto f_opt = FormatAcceleratorText(opt.string);
    q.display_options.push_back(f_opt.text);
    if (f_opt.unsupported_formula) q.formula_unsupported = true;
  }

  out = std::move(q);
  return true;
}

std::string QuoteJson(std::string_view s) {
  std::ostringstream out;
  out << '"';
  for (const unsigned char ch : s) {
    switch (ch) {
      case '"':
        out << "\\\"";
        break;
      case '\\':
        out << "\\\\";
        break;
      case '\b':
        out << "\\b";
        break;
      case '\f':
        out << "\\f";
        break;
      case '\n':
        out << "\\n";
        break;
      case '\r':
        out << "\\r";
        break;
      case '\t':
        out << "\\t";
        break;
      default:
        if (ch < 0x20u) {
          out << "\\u" << std::hex << std::setw(4) << std::setfill('0')
              << static_cast<int>(ch) << std::dec;
        } else {
          out << static_cast<char>(ch);
        }
    }
  }
  out << '"';
  return out.str();
}

void WriteCommonFields(std::ostringstream& out, const ItemVersion& version,
                       const std::string& id) {
  out << "{\"student\":" << QuoteJson(version.student)
      << ",\"revision\":" << version.revision
      << ",\"today\":" << QuoteJson(version.today)
      << ",\"id\":" << QuoteJson(id);
}

}  // namespace

bool DecodeStudentsResponse(std::string_view json, StudentRoster& out) {
  JsonVal root;
  if (json.size() > kMaxAcceleratorJsonBytes || !Parser(json).Parse(root)) return false;
  const auto* list = Field(root, "students");
  if (!list || list->kind != JsonVal::Kind::Array || list->array.empty() ||
      list->array.size() > 32) return false;
  StudentRoster parsed;
  for (const auto& item : list->array) {
    StudentProfile s;
    if (!StrField(item, "student", s.id, false, 128) ||
        !StrField(item, "name", s.name, false, 128) ||
        !StrField(item, "grade", s.grade, false, 16) || !IsValidGrade(s.grade)) return false;
    for (unsigned char c : s.id)
      if (!std::isalnum(c) && c != '-' && c != '_') return false;
    for (const auto& other : parsed) if (other.id == s.id) return false;
    parsed.push_back(std::move(s));
  }
  out = std::move(parsed);
  return true;
}

bool DecodeSummaryResponse(std::string_view json, SummarySnapshot& out) {
  JsonVal root;
  if (!Parser(json).Parse(root)) return false;
  return ParseSummaryRoot(root, out);
}

bool DecodeCardsResponse(std::string_view json, LessonResponse& out) {
  JsonVal root;
  if (!Parser(json).Parse(root)) return false;
  LessonResponse res;
  if (!ParseSummaryRoot(root, res.summary) ||
      !ParseSubjects(root, res.subjects)) {
    return false;
  }
  if (const auto* card = Field(root, "card");
      card && card->kind != JsonVal::Kind::Null) {
    FlashcardItem c;
    if (!ParseCard(*card, c)) return false;
    res.card = std::move(c);
  }
  out = std::move(res);
  return true;
}

bool DecodeQuestionsResponse(std::string_view json, LessonResponse& out) {
  JsonVal root;
  if (!Parser(json).Parse(root)) return false;
  LessonResponse res;
  if (!ParseSummaryRoot(root, res.summary) ||
      !ParseSubjects(root, res.subjects)) {
    return false;
  }
  if (const auto* question = Field(root, "question");
      question && question->kind != JsonVal::Kind::Null) {
    QuestionItem q;
    if (!ParseQuestion(*question, q)) return false;
    res.question = std::move(q);
  }
  out = std::move(res);
  return true;
}

bool DecodeWriteResponse(std::string_view json, bool require_answer_result,
                         WriteResponse& out) {
  JsonVal root;
  if (!Parser(json).Parse(root)) return false;
  WriteResponse res;
  if (!ParseSummaryRoot(root, res.summary)) return false;

  const auto* r = Field(root, "result");
  if (r && r->kind != JsonVal::Kind::Null) {
    if (r->kind != JsonVal::Kind::Object) return false;
    AnswerResult ar;
    if (!BoolField(*r, "correct", ar.correct) ||
        !IntField(*r, "answer", ar.answer, 0, 3) ||
        !StrField(*r, "explanation", ar.explanation, true, 4096)) {
      return false;
    }
    ar.display_explanation = FormatAcceleratorText(ar.explanation).text;
    res.result = std::move(ar);
  } else if (require_answer_result) {
    return false;
  }

  // A malformed optional preview never invalidates an otherwise valid receipt.
  if (StrField(root, "nextSubject", res.next_subject, true, 32)) {
    auto next = std::make_shared<LessonResponse>();
    const auto* item = Field(root, require_answer_result ? "question" : "card");
    if (item && ParseSubjects(root, next->subjects) &&
        (require_answer_result ? ParseQuestion(*item, next->question.emplace())
                               : ParseCard(*item, next->card.emplace()))) {
      next->summary = res.summary;
      res.next = std::move(next);
    }
  }

  out = std::move(res);
  return true;
}

bool DecodeErrorResponse(std::string_view json, std::string& error_message) {
  JsonVal root;
  if (!Parser(json).Parse(root)) return false;
  return StrField(root, "error", error_message, false, 512);
}

std::string EncodeCardReviewRequest(const ItemVersion& version,
                                    const std::string& card_id,
                                    CardRating rating, const std::string* next_subject) {
  if (!version.valid() || card_id.empty()) return {};
  std::ostringstream out;
  WriteCommonFields(out, version, card_id);
  if (next_subject) out << ",\"nextSubject\":" << QuoteJson(*next_subject);
  out << ",\"rating\":" << QuoteJson(RatingWireName(rating)) << '}';
  const std::string body = out.str();
  return body.size() <= kMaxAcceleratorWriteBytes ? body : std::string{};
}

std::string EncodeAnswerRequest(const ItemVersion& version,
                                const std::string& question_id,
                                int choice, const std::string* next_subject) {
  if (!version.valid() || question_id.empty() || choice < 0 || choice > 3) {
    return {};
  }
  std::ostringstream out;
  WriteCommonFields(out, version, question_id);
  if (next_subject) out << ",\"nextSubject\":" << QuoteJson(*next_subject);
  out << ",\"choice\":" << choice << '}';
  const std::string body = out.str();
  return body.size() <= kMaxAcceleratorWriteBytes ? body : std::string{};
}

std::string EncodeCheckinRequest(const ItemVersion& version,
                                 const std::string& task_id,
                                 MathCheckinMode mode) {
  if (!version.valid()) return {};
  if (task_id != "chinese" && task_id != "english" && task_id != "math") {
    return {};
  }
  if (task_id == "math") {
    if (mode != MathCheckinMode::Normal && mode != MathCheckinMode::Hard) {
      return {};
    }
  } else if (mode != MathCheckinMode::None) {
    return {};
  }

  std::ostringstream out;
  WriteCommonFields(out, version, task_id);
  if (task_id == "math") {
    out << ",\"mode\":" << QuoteJson(MathModeWireName(mode));
  }
  out << '}';
  const std::string body = out.str();
  return body.size() <= kMaxAcceleratorWriteBytes ? body : std::string{};
}

}  // namespace claw4::accelerator
