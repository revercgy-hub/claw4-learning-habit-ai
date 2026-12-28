// V6 Learning Accelerator HTTP client over sync::HttpTransport (portable C++17).
// Supports:
//  1) Family Backend Proxy mode (recommended): reuses device challenge/auth token
//     against `/api/v1/children/{child_id}/accelerator/{action}` on the Claw4
//     Family Backend, which forwards with server-held CLAW4_TOKEN.
//  2) Direct Device Token mode (optional/test): sends `Authorization: Bearer <token>`
//     directly to `/api/device/{action}` on the Learning Accelerator service.
//
// Hard security invariants:
//  * NEVER allows `/api/claw4-simulator` or `/api/store` in base_url or path.
//  * NEVER attaches `X-Claw4-Simulator` header.
//  * NEVER logs tokens, child names, or study content.
#pragma once

#include <cstdint>
#include <string>

#include "accelerator/accelerator_types.h"
#include "sync/http_transport.h"

namespace claw4::accelerator {

class AcceleratorClient {
 public:
  // Creates a client targeting `<base_url><route_prefix>/<action>`.
  // - For direct device mode: `route_prefix = "/api/device"`
  // - For family backend adapter mode:
  //   `route_prefix = "/api/v1/children/" + child_id + "/accelerator"`
  AcceleratorClient(sync::HttpTransport& transport, std::string base_url,
                    std::string route_prefix = "/api/device",
                    int64_t timeout_ms = 5000);

  static std::string FamilyBackendRoutePrefix(const std::string& child_id);
  static bool IsSafeEndpointUrl(const std::string& url);

  void setNextSubject(const std::string& subject) { next_subject_ = subject; }
  void setStudent(const std::string& id) { student_ = id; }
  void setDemoGrade(int grade) { demo_grade_ = grade; }
  void setBearerToken(std::string token) { bearer_token_ = std::move(token); }
  const std::string& bearerToken() const { return bearer_token_; }
  void clearBearerToken() { bearer_token_.clear(); }

  ApiOutcome fetchToday(SummarySnapshot& out, bool roster_only = false);
  ApiOutcome fetchStudents(StudentRoster& out);
  ApiOutcome fetchCard(const std::string& subject, LessonResponse& out);
  ApiOutcome fetchQuestion(const std::string& subject, LessonResponse& out);

  ApiOutcome submitCardReview(const ItemVersion& version,
                              const std::string& card_id, CardRating rating,
                              WriteResponse& out);
  ApiOutcome submitAnswer(const ItemVersion& version,
                          const std::string& question_id, int choice,
                          WriteResponse& out);
  ApiOutcome submitCheckin(const ItemVersion& version,
                           const std::string& task_id, MathCheckinMode mode,
                           WriteResponse& out);

 private:
  sync::HttpResponse Perform(const std::string& method,
                             const std::string& action_and_query,
                             const std::string& body, bool& url_rejected);
  static ApiOutcome ClassifyFailure(const sync::HttpResponse& resp,
                                    bool is_write);
  static std::string JoinUrl(const std::string& base,
                             const std::string& prefix,
                             const std::string& action);
  static std::string UrlEncodeComponent(const std::string& raw);

  sync::HttpTransport& transport_;
  std::string base_url_;
  std::string route_prefix_;
  int64_t timeout_ms_;
  std::optional<std::string> next_subject_;
  std::string student_;
  int demo_grade_ = 0;
  std::string bearer_token_;
};

}  // namespace claw4::accelerator
