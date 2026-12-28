#include "accelerator/accelerator_client.h"

#include <cstdio>
#include <utility>
#include <vector>

#include "accelerator/accelerator_codec.h"

namespace claw4::accelerator {

namespace {
ApiOutcome UncertainWrite(int status) {
  return {ErrorKind::NetworkUncertain, status, "提交结果待核对，请刷新确认进度"};
}

// A v1 write commits exactly one revision on the same learner and study day.
bool ValidReceipt(const sync::HttpResponse& resp, const ItemVersion& v,
                  bool answer, WriteResponse& out) {
  if (resp.status != 200 || !DecodeWriteResponse(resp.body, answer, out)) return false;
  const auto& s = out.summary;
  return s.student == v.student && s.today == v.today &&
         s.revision > v.revision && s.revision - v.revision == 1;
}
}  // namespace

AcceleratorClient::AcceleratorClient(sync::HttpTransport& transport,
                                     std::string base_url,
                                     std::string route_prefix,
                                     int64_t timeout_ms)
    : transport_(transport),
      base_url_(std::move(base_url)),
      route_prefix_(std::move(route_prefix)),
      timeout_ms_(timeout_ms) {}

std::string AcceleratorClient::FamilyBackendRoutePrefix(
    const std::string& child_id) {
  if (child_id.empty()) return {};
  for (const char c : child_id) {
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) return {};
  }
  return "/api/v1/children/" + child_id + "/accelerator";
}

bool AcceleratorClient::IsSafeEndpointUrl(const std::string& url) {
  if (url.empty()) return false;
  if (url.find("http://") != 0 && url.find("https://") != 0) return false;
  if (url.find_first_of("@#\\\r\n\t ") != std::string::npos) return false;
  // Strictly forbid browser simulator or full-store endpoints on device client.
  if (url.find("claw4-simulator") != std::string::npos) return false;
  if (url.find("/api/store") != std::string::npos) return false;
  return true;
}

std::string AcceleratorClient::JoinUrl(const std::string& base,
                                       const std::string& prefix,
                                       const std::string& action) {
  if (base.empty() || prefix.empty() || action.empty()) return {};
  std::string out = base;
  if (!out.empty() && out.back() == '/') out.pop_back();
  if (prefix.front() != '/') out.push_back('/');
  out += prefix;
  if (!out.empty() && out.back() == '/') out.pop_back();
  if (action.front() != '/') out.push_back('/');
  out += action;
  return out;
}

std::string AcceleratorClient::UrlEncodeComponent(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (const unsigned char c : raw) {
    const bool unreserved = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                            c == '.' || c == '~';
    if (unreserved) {
      out.push_back(static_cast<char>(c));
    } else {
      char buf[4];
      std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned>(c));
      out.append(buf, 3);
    }
  }
  return out;
}

sync::HttpResponse AcceleratorClient::Perform(
    const std::string& method, const std::string& action_and_query,
    const std::string& body, bool& url_rejected) {
  url_rejected = false;
  std::string full_url = JoinUrl(base_url_, route_prefix_, action_and_query);
  if (demo_grade_ && (!student_.empty() || action_and_query == "students")) {
    url_rejected = true;
    return {};
  }
  if (!student_.empty() && action_and_query != "students") {
    full_url += (action_and_query.find('?') == std::string::npos ? "?student=" : "&student=");
    full_url += UrlEncodeComponent(student_);
  }
  if (demo_grade_) {
    full_url += (action_and_query.find('?') == std::string::npos ? "?demo=" : "&demo=");
    full_url += std::to_string(demo_grade_);
  }
  if (!IsSafeEndpointUrl(full_url)) {
    url_rejected = true;
    return {};
  }
  std::vector<std::pair<std::string, std::string>> headers;
  if (method == "POST") {
    headers.emplace_back("Content-Type", "application/json");
  }
  if (!bearer_token_.empty()) {
    headers.emplace_back("Authorization", "Bearer " + bearer_token_);
  }
  return transport_.request(method, full_url, headers, body, timeout_ms_);
}

ApiOutcome AcceleratorClient::ClassifyFailure(const sync::HttpResponse& resp,
                                              bool is_write) {
  // A gateway may fail after the upstream transaction has committed.
  if (is_write && (!resp.transport_ok || resp.status == 408 || resp.status >= 500)) {
    return UncertainWrite(resp.transport_ok ? resp.status : 0);
  }
  ApiOutcome out;
  if (!resp.transport_ok) {
    out.error = ErrorKind::Network;
    out.message = "网络连接失败，请检查网络后刷新";
    return out;
  }
  out.http_status = resp.status;
  std::string server_err;
  if (DecodeErrorResponse(resp.body, server_err)) {
    out.message = std::move(server_err);
  }

  if (resp.status == 401 || resp.status == 403) {
    out.error = ErrorKind::Unauthorized;
    if (out.message.empty()) out.message = "设备未绑定或登录已失效";
  } else if (resp.status == 404) {
    out.error = ErrorKind::NotFound;
    if (out.message.empty()) out.message = "找不到学习档案或接口不可用";
  } else if (resp.status == 409) {
    out.error = ErrorKind::Conflict;
    if (out.message.empty()) out.message = "档案或日期已更新，请刷新进度";
  } else if (resp.status == 400 || resp.status == 413 || resp.status == 422) {
    out.error = ErrorKind::Rejected;
    if (out.message.empty()) out.message = "内容无效或已提交，请刷新进度";
  } else if (resp.status >= 500 && resp.status <= 599) {
    out.error = ErrorKind::Server;
    if (out.message.empty()) out.message = "学习服务暂不可用，请稍后重试";
  } else {
    out.error = ErrorKind::Protocol;
    if (out.message.empty()) out.message = "学习服务响应异常";
  }
  return out;
}

ApiOutcome AcceleratorClient::fetchStudents(StudentRoster& out) {
  if (bearer_token_.empty()) return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  bool rejected = false;
  auto resp = Perform("GET", "students", "", rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "学习档案配置错误"};
  if (!resp.transport_ok || resp.status != 200) return ClassifyFailure(resp, false);
  if (!DecodeStudentsResponse(resp.body, out))
    return {ErrorKind::Protocol, 200, "学生名单异常"};
  return {ErrorKind::None, 200, {}};
}

ApiOutcome AcceleratorClient::fetchToday(SummarySnapshot& out, bool roster_only) {
  if (roster_only) {
    out = {};
    out.family_roster = true;
    return fetchStudents(out.students);
  }
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  bool rejected = false;
  const auto resp = Perform("GET", "today", "", rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, false);
  }
  if (!DecodeSummaryResponse(resp.body, out) ||
      (!student_.empty() && (!out.family_roster || student_ != out.student))) {
    return {ErrorKind::Protocol, resp.status, "学习进度数据格式异常"};
  }
  if (out.family_roster) {
    auto result = fetchStudents(out.students);
    if (!result.ok()) return result;
    for (const auto& profile : out.students)
      if (profile.id == out.student) return result;
    return {ErrorKind::Unauthorized, 403, "请重新选择学生"};
  }
  return {ErrorKind::None, resp.status, {}};
}

ApiOutcome AcceleratorClient::fetchCard(const std::string& subject,
                                        LessonResponse& out) {
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  std::string action = "cards";
  if (!subject.empty()) {
    action += "?subject=" + UrlEncodeComponent(subject);
  }
  bool rejected = false;
  const auto resp = Perform("GET", action, "", rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, false);
  }
  if (!DecodeCardsResponse(resp.body, out) ||
      (!student_.empty() && (out.summary.student != student_ || out.summary.demo_grade))) {
    return {ErrorKind::Protocol, resp.status, "闪卡数据格式异常"};
  }
  return {ErrorKind::None, resp.status, {}};
}

ApiOutcome AcceleratorClient::fetchQuestion(const std::string& subject,
                                            LessonResponse& out) {
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  std::string action = "questions";
  if (!subject.empty()) {
    action += "?subject=" + UrlEncodeComponent(subject);
  }
  bool rejected = false;
  const auto resp = Perform("GET", action, "", rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, false);
  }
  if (!DecodeQuestionsResponse(resp.body, out) ||
      (!student_.empty() && (out.summary.student != student_ || out.summary.demo_grade))) {
    return {ErrorKind::Protocol, resp.status, "题目数据格式异常"};
  }
  return {ErrorKind::None, resp.status, {}};
}

ApiOutcome AcceleratorClient::submitCardReview(const ItemVersion& version,
                                               const std::string& card_id,
                                               CardRating rating,
                                               WriteResponse& out) {
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  if (!student_.empty() && student_ != version.student)
    return {ErrorKind::Conflict, 409, "学生已切换，请刷新进度"};
  const std::string body = EncodeCardReviewRequest(version, card_id, rating, next_subject_ ? &*next_subject_ : nullptr);
  if (body.empty()) {
    return {ErrorKind::Rejected, 400, "提交参数无效"};
  }
  bool rejected = false;
  const auto resp = Perform("POST", "cards/review", body, rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, true);
  }
  if (!ValidReceipt(resp, version, false, out)) return UncertainWrite(resp.status);
  return {ErrorKind::None, resp.status, {}};
}

ApiOutcome AcceleratorClient::submitAnswer(const ItemVersion& version,
                                           const std::string& question_id,
                                           int choice, WriteResponse& out) {
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  if (!student_.empty() && student_ != version.student)
    return {ErrorKind::Conflict, 409, "学生已切换，请刷新进度"};
  const std::string body = EncodeAnswerRequest(version, question_id, choice, next_subject_ ? &*next_subject_ : nullptr);
  if (body.empty()) {
    return {ErrorKind::Rejected, 400, "提交选项无效"};
  }
  bool rejected = false;
  const auto resp = Perform("POST", "answers", body, rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, true);
  }
  if (!ValidReceipt(resp, version, true, out)) return UncertainWrite(resp.status);
  if (out.result->correct != (out.result->answer == choice)) return UncertainWrite(resp.status);
  return {ErrorKind::None, resp.status, {}};
}

ApiOutcome AcceleratorClient::submitCheckin(const ItemVersion& version,
                                            const std::string& task_id,
                                            MathCheckinMode mode,
                                            WriteResponse& out) {
  if (bearer_token_.empty()) {
    return {ErrorKind::Unauthorized, 401, "设备未绑定"};
  }
  if (!student_.empty() && student_ != version.student)
    return {ErrorKind::Conflict, 409, "学生已切换，请刷新进度"};
  const std::string body = EncodeCheckinRequest(version, task_id, mode);
  if (body.empty()) {
    return {ErrorKind::Rejected, 400, "打卡任务参数无效"};
  }
  bool rejected = false;
  const auto resp = Perform("POST", "checkin", body, rejected);
  if (rejected) return {ErrorKind::Protocol, 0, "非法的学习服务地址"};
  if (!resp.transport_ok || resp.status < 200 || resp.status >= 300) {
    return ClassifyFailure(resp, true);
  }
  if (!ValidReceipt(resp, version, false, out)) return UncertainWrite(resp.status);
  const auto task = out.summary.counts.offline.find(task_id);
  if (task == out.summary.counts.offline.end() ||
      task->second.status != OfflineStatus::Pending || task->second.mode != mode) {
    return UncertainWrite(resp.status);
  }
  return {ErrorKind::None, resp.status, {}};
}

}  // namespace claw4::accelerator
