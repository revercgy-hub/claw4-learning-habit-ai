#pragma once

#ifdef CLAW4_LEARNING_PREVIEW
#include <optional>
#include <string_view>

#include "sync/backend_client.h"
#include "sync/backend_provisioning.h"
#include "application/coordinator.h"
#include "accelerator/accelerator_session.h"

namespace claw4::v6 {

struct LearningTodayUpdate {
  std::optional<sync::wire::TodayResponse> snapshot;
};

struct AcceleratorAsyncResult {
  uint64_t seq = 0;
  accelerator::AsyncOpKind kind = accelerator::AsyncOpKind::None;
  accelerator::ApiOutcome outcome;
  std::optional<accelerator::SummarySnapshot> summary;
  std::optional<accelerator::LessonResponse> lesson;
  std::optional<accelerator::WriteResponse> write_res;
};

using LearningUploadResult = std::function<void(application::SyncRequestEnvelope, sync::SyncClient::Response)>;
using AcceleratorResultCallback = std::function<void(const AcceleratorAsyncResult&)>;

bool LearningTodayMatches(const sync::wire::TodayResponse& today, const domain::ChildId& child,
                          int64_t trusted_epoch_ms);
bool LearningTodayDateMatches(std::string_view date, int64_t trusted_epoch_ms);
bool StartLearningTodayWorker(sync::ProvisionedBackendConfig config,
                              std::function<void(LearningTodayUpdate)> apply,
                              LearningUploadResult uploaded,
                              AcceleratorResultCallback accel_done = {});
bool QueueLearningUpload(application::SyncRequestEnvelope envelope);
bool QueueAcceleratorRequest(accelerator::AsyncRequestSpec request);

}  // namespace claw4::v6
#endif
