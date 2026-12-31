#include "learning_preview.h"
#include "sdkconfig.h"
#ifdef CONFIG_CAMERA_OV2710
#include "photo_session.h"
#include <cstring>
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#ifdef CLAW4_LEARNING_PREVIEW
#include "application.h"
#include "accelerator_lvgl_view.h"
#include "application/learning_voice_commands.h"
#include "assets/lang_config.h"
#include "learning_today.h"
#include "learning_pairing.h"
#include "learning_voice_mcp.h"
#include "metalio_claw4/device/ports/nvs_backend_provisioning.h"
#include "metalio_claw4/device/ports/nvs_outbox_storage.h"
#include "timer_preview.h"
#include "ui_fonts.h"
#include "preview_pages.h"
#include <material_symbols.h>

#include <esp_log.h>
#include <esp_lvgl_port.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <memory>
#include <string_view>

LV_FONT_DECLARE(font_noto_sans_basic_30_4);

namespace {
using namespace claw4;
using Kind = application::LearningVoiceKind;
using Status = application::LearningVoiceStatus;
constexpr char kTag[] = "Claw4Learning";
constexpr uint32_t kInk = 0x233D3B, kMuted = 0x4B6461, kMint = 0xBDE9D1;
constexpr uint32_t kLilac = 0xE9DFF6, kPaper = 0xF7F3E9, kWhite = 0xFFFDF7;
const application::LearningVoiceBinding binding{{"v6-preview"}, {"demo"}, 1};

sync::ProvisionedBackendConfig ReadPairing() {
  sync::ProvisionedBackendConfig config;
  bool allow_legacy = false;
  config = Claw4LearningPairingRead(allow_legacy);
  if (!allow_legacy) return config;
  metalio::NvsBackendProvisioning provisioning;
  if (provisioning.load(config) != sync::ProvisioningStatus::Ready ||
      config.device_secret.size() != 64 ||
      config.device_secret.find_first_not_of("0123456789abcdef") != std::string::npos) return {};
  return config;
}

class Clock final : public ports::ClockPort {
 public:
  int64_t epochSeconds() override { return 0; }
  int64_t monotonicMs() override { return esp_timer_get_time() / 1000; }
  bool isTimeSynced() override { return false; }
};
class NoReminderStorage final : public reminder::ReminderStore {
 public:
  bool load(std::vector<reminder::ReminderRecord>& out) override { out.clear(); return true; }
  bool save(const std::vector<reminder::ReminderRecord>&) override { return false; }
};

std::string Id(const char* kind) {
  char result[48];
  std::snprintf(result, sizeof(result), "%s-%08x%08x%08x", kind,
                unsigned(esp_random()), unsigned(esp_random()), unsigned(esp_random()));
  return result;
}

struct Runtime {
  sync::ProvisionedBackendConfig pairing = ReadPairing();
  const bool paired = pairing.complete();
  const application::LearningVoiceBinding identity = paired
      ? application::LearningVoiceBinding{{pairing.device_id}, {pairing.child_id}, 0} : binding;
  Clock clock;
  time::TimeAuthority calendar{clock, "local-preview"};
  NoReminderStorage reminder_store;
  reminder::ReminderCore reminders{{}, reminder_store, calendar};
#if __has_include("learning_family.inc")
  metalio::NvsOutboxStorage storage{paired ? "family_study" : "family_off"};
#else
  metalio::NvsOutboxStorage storage{paired ? "claw4_v6study" : "claw4_v6demo"};
#endif
  domain::DomainReducer reducer;
  application::AppCoordinator coordinator{storage, reducer, {.allow_baseline_rebase = false}};
  application::LearningVoiceCommands commands{coordinator, reminders};
  accelerator::AcceleratorSession accel;
  bool show_accelerator = true;
  bool learning_open = false;
  int64_t next_accel_poll_ms = 0;
  domain::TaskId selection{"math"};
  domain::SessionId cue_session;
  bool ready = false, confirming = false, cue_played = false;
  std::string voice_connection;
  int64_t voice_epoch = 0;
  bool voice_confirmation = false;
  bool backend_authorized = false;
  bool worker_started = false;
  bool upload_inflight = false;
  bool upload_blocked = false;
  bool records_pending = false;
  int64_t next_upload_ms = 0;
  std::optional<int64_t> snapshot_epoch;
  std::string snapshot_date;
  const char* feedback = "";

  Runtime() {
    sync::OutboxState previous;
    const auto presence = storage.loadWithPresence(previous);
    const bool snapshot_owned = !paired ||
        (std::all_of(previous.domain.tasks.begin(), previous.domain.tasks.end(), [&](const auto& task) {
           return task.child_id == identity.child_id;
         }) && (!previous.domain.active_session ||
                (previous.domain.active_session->device_id == identity.device_id &&
                 previous.domain.active_session->child_id == identity.child_id)) &&
         std::all_of(previous.pending.begin(), previous.pending.end(), [&](const auto& row) {
           return row.device_id == identity.device_id && row.child_id == identity.child_id;
         }));
    ready = presence != metalio::NvsOutboxStorage::StateReadStatus::Error && snapshot_owned &&
            coordinator.prepareAfterBoot(clock.monotonicMs());
    ESP_LOGI(kTag, "LEARNING_BOUND=%d", paired ? 1 : 0);
    accel.setConfigured(paired);
    show_accelerator = paired;
    if (ready && !paired && presence == metalio::NvsOutboxStorage::StateReadStatus::Missing) {
      domain::Task math;
      math.task_id = {"math"};
      math.child_id = binding.child_id;
      math.title = "Math warm-up";
      math.status = domain::TaskStatus::Ready;
      math.estimated_minutes = 1;
      math.version = 1;
      auto reading = math;
      reading.task_id = {"reading"};
      reading.title = "Reading break";
      ready = coordinator.applyTodaySnapshot({math, reading});
    }
    ESP_LOGI(kTag, "LOCAL_PREVIEW_READY=%d", ready ? 1 : 0);
  }
  domain::ReducerContext context(int64_t now) {
    return {identity.device_id, identity.child_id, now / 1000, clock.monotonicMs(),
            [] { return domain::EventId{Id("event")}; },
            [] { return domain::SessionId{Id("study")}; }};
  }
  void RefreshConnection() {
    auto next = Application::GetInstance().LearningConnectionId();
    if (next == voice_connection) return;
    voice_connection = std::move(next);
    if (voice_confirmation) {
      commands.cancelConfirmation();
      confirming = voice_confirmation = false;
    }
    if (voice_connection.empty()) {
      voice_epoch = 0;
    } else {
      const uint64_t random = (uint64_t(esp_random()) << 32) | esp_random();
      voice_epoch = int64_t((random & 0x3ffffffffffffffeULL) + 2);
    }
  }
  application::LearningVoiceBinding TouchBinding() const {
    return {identity.device_id, identity.child_id, voice_confirmation ? voice_epoch : 1};
  }
  std::optional<int64_t> Today(int64_t now) const {
    return snapshot_epoch && *snapshot_epoch <= now && v6::LearningTodayDateMatches(snapshot_date, now)
        ? snapshot_epoch : std::nullopt;
  }
  void ApplyToday(v6::LearningTodayUpdate update) {
    if (!update.snapshot) {
      backend_authorized = false;
      snapshot_epoch.reset();
      if (voice_confirmation) {
        commands.cancelConfirmation();
        confirming = voice_confirmation = false;
      }
      return;
    }
    auto& today = *update.snapshot;
    const auto now = Claw4TimerPreviewTrustedTime();
    if (!now || !v6::LearningTodayMatches(today, identity.child_id, *now)) return;
    if (!backend_authorized) {
      coordinator.resetAuthPause();
      next_upload_ms = 0;
    }
    backend_authorized = true;
    // An authenticated device can drain its queue even if a larger snapshot
    // cannot fit until pending events have been acknowledged.
    if (!coordinator.applyTodaySnapshot(today.tasks)) return;
    if (!snapshot_epoch || snapshot_date != today.date) {
      ESP_LOGI(kTag, "LEARNING_TODAY_READY count=%u", static_cast<unsigned>(today.tasks.size()));
    }
    snapshot_date = std::move(today.date);
    snapshot_epoch = now;
  }
  void TickUpload() {
    if (!worker_started || upload_inflight || clock.monotonicMs() < next_upload_ms)
      return;
    next_upload_ms = clock.monotonicMs() + 2'000;
    records_pending = coordinator.pendingCount() > 0;
    if (!records_pending || !backend_authorized) return;
    auto outgoing = coordinator.prepareSync(8);
    if (outgoing.auth_paused || outgoing.request.events.empty()) return;
    if (outgoing.request.device_id != identity.device_id ||
        !std::all_of(outgoing.request.events.begin(), outgoing.request.events.end(), [&](const auto& row) {
          return row.device_id == identity.device_id && row.child_id == identity.child_id;
        })) {
      upload_blocked = true;
      next_upload_ms = clock.monotonicMs() + 60'000;
      return;
    }
    upload_inflight = v6::QueueLearningUpload(std::move(outgoing));
  }
  void UploadFinished(application::SyncRequestEnvelope sent, sync::SyncClient::Response result) {
    upload_inflight = false;
    const auto before = coordinator.lastAcked();
    const auto applied = coordinator.applySyncResult(sent, result);
    const auto after = coordinator.lastAcked();
    records_pending = coordinator.pendingCount() > 0;
    upload_blocked = applied.outcome == application::SyncOutcome::Blocked;
    if (after > before && applied.outcome == application::SyncOutcome::Synced) {
      next_upload_ms = 0;
      ESP_LOGI(kTag, "LEARNING_UPLOAD_ACK count=%d", int(after - before));
    } else {
      const auto wait = std::max<int64_t>(2'000, coordinator.backoffDelayMs());
      next_upload_ms = clock.monotonicMs() + (applied.outcome == application::SyncOutcome::Blocked ? 30'000 : wait);
    }
  }
};

enum class Tap { Open, Close, SelectFirst, SelectSecond, StartPause, Finish, Confirm, Cancel, Next, ShowAccelerator };
std::unique_ptr<Runtime> runtime;
std::atomic<bool> refresh_pending{false};
lv_obj_t *host_panel, *panel, *counter, *progress, *state_label, *feedback_label, *subtitle;
lv_obj_t *primary, *finish, *confirm, *cancel, *next_tasks, *accel_switch_btn, *task[2];
v6::AcceleratorLvglWidgets accel_widgets;
#ifdef CLAW4_FAMILY_SMOKE
lv_obj_t* smoke_entry = nullptr;
void RunFamilySmoke(Runtime& r) {
  static v6::FamilySmoke smoke;
  static bool started = false;
  static int64_t next_ms = 0, deadline = 0;
  const auto now = r.clock.monotonicMs();
  if (smoke.failed || smoke.done() || now < next_ms) return;
  next_ms = now + 1000;
  if (!started) {
    if (!smoke.eligible(r.accel) || r.accel.alarmActive() || r.accel.busy() ||
        !smoke_entry || !lv_obj_is_visible(smoke_entry)) return;
    started = true;
    deadline = now + 120000;
    ESP_LOGI(kTag, "FAMILY_SMOKE_START");
    lv_obj_send_event(smoke_entry, LV_EVENT_CLICKED, nullptr);
    return;
  }
  const int before = smoke.step;
  if (now >= deadline) smoke.failed = true;
  else smoke.advance(accel_widgets, r.accel);
  if (smoke.failed) ESP_LOGE(kTag, "FAMILY_SMOKE_STOP step=%d", smoke.step);
  else if (smoke.done()) ESP_LOGI(kTag, "FAMILY_SMOKE_PASS steps=%d", smoke.step);
  else if (before != smoke.step) ESP_LOGI(kTag, "FAMILY_SMOKE_STEP=%d", smoke.step);
}
#endif
std::size_t task_page = 0;

void Show(lv_obj_t* obj, bool show) {
  if (show && lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  if (!show && !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}
void Text(lv_obj_t* obj, const char* value) {
  if (std::string_view(lv_label_get_text(obj)) != value) lv_label_set_text(obj, value);
}
std::string_view DisplayTaskTitle(const domain::Task& item, bool local_demo) {
  // Translate persisted local demo seeds for display only; backend titles stay exact.
  if (local_demo && item.task_id.value == "math" && item.title == "Math warm-up") return "数学热身";
  if (local_demo && item.task_id.value == "reading" && item.title == "Reading break") return "阅读休息";
  return item.title;
}
void Color(lv_obj_t* obj, uint32_t color) {
  const auto value = lv_color_hex(color);
  if (!lv_color_eq(lv_obj_get_style_bg_color(obj, LV_PART_MAIN), value))
    lv_obj_set_style_bg_color(obj, value, LV_PART_MAIN);
}
void DispatchAcceleratorSpec(Runtime& r, std::optional<accelerator::AsyncRequestSpec> spec) {
  if (!spec.has_value()) return;
  if (!r.paired || !r.worker_started || !v6::QueueAcceleratorRequest(*spec)) {
    const accelerator::ApiOutcome err{
        r.paired ? accelerator::ErrorKind::Network
                 : accelerator::ErrorKind::Unauthorized,
        r.paired ? 0 : 401,
        r.paired ? "学习连接正忙，请稍后刷新" : "设备未绑定学习档案"};
    std::optional<accelerator::AsyncRequestSpec> unused;
    if (spec->kind == accelerator::AsyncOpKind::FetchToday) {
      r.accel.completeToday(spec->seq, err, nullptr);
    } else if (spec->kind == accelerator::AsyncOpKind::FetchCard ||
               spec->kind == accelerator::AsyncOpKind::FetchQuestion) {
      r.accel.completeLesson(spec->seq, err, nullptr);
    } else {
      r.accel.completeWrite(spec->seq, err, nullptr, unused);
    }
  }
}

void Refresh() {
  auto& r = *runtime;
  if (r.paired) r.RefreshConnection();
  r.accel.setAlarmActive(Claw4TimerPreviewIsRinging());
  // The worker starts before Wi-Fi. A failed first fetch blocks background
  // polling, so wait for an authenticated snapshot before auto-loading.
  // Explicit taps still call openToday() independently.
  if (r.paired && r.worker_started && r.backend_authorized && r.show_accelerator &&
      !r.accel.choosingStudent() &&
      r.clock.monotonicMs() >= r.next_accel_poll_ms) {
    r.next_accel_poll_ms = r.clock.monotonicMs() + 30'000;
    if (!r.accel.summary().has_value() && !r.accel.busy() &&
        r.accel.errorKind() == accelerator::ErrorKind::None) {
      DispatchAcceleratorSpec(r, r.accel.openToday());
    } else {
      DispatchAcceleratorSpec(r, r.accel.pollBackgroundSummary());
    }
  }
  r.TickUpload();
  const auto& state = r.coordinator.state();
  ui::ViewState view;
  view.domain.active_session = state.active_session;
  const auto focus = ui::buildFocus(view, r.clock.monotonicMs());
  if (r.cue_session != focus.session_id) {
    r.cue_session = focus.session_id;
    r.cue_played = false;
  }
  const bool due = focus.running && focus.timeout_prompt;
  auto& app = Application::GetInstance();
  if (due && !r.cue_played && !Claw4TimerPreviewIsRinging() &&
      app.GetDeviceState() == kDeviceStateIdle && app.GetAudioService().IsPlaybackIdle()) {
    app.PlaySound(Lang::Sounds::OGG_VIBRATION);
    r.cue_played = true;
    ESP_LOGI(kTag, "LOCAL_FOCUS_CUE");
  }
  const auto now = Claw4TimerPreviewTrustedTime();
  const auto& study_snapshot = r.accel.summary();
  r.accel.updateCacheClock(r.clock.monotonicMs(), now && study_snapshot &&
      v6::LearningTodayDateMatches(study_snapshot->today, *now));
  if (r.confirming && !r.commands.confirmationPending(now.value_or(0))) {
    r.commands.cancelConfirmation();
    r.confirming = r.voice_confirmation = false;
    r.feedback = "确认已过期";
  }
  if (!lvgl_port_lock(100)) return;
  const bool force_focus_confirm = r.confirming || focus.has_session;
  const bool showing_accel = r.show_accelerator && !force_focus_confirm;
  Show(accel_widgets.root, showing_accel);
  Show(panel, !showing_accel);
  Show(accel_switch_btn, !force_focus_confirm);
  if (showing_accel) {
    v6::RenderAcceleratorLvglView(accel_widgets, r.accel, true);
#ifdef CLAW4_FAMILY_SMOKE
    RunFamilySmoke(r);
#endif
  }
  Text(subtitle, r.paired ? "已连接学习 · 专注计时" : "本地预览 · 示例任务");
  Text(counter, focus.has_session ? focus.countdown_text.c_str() : "--:--");
  const bool current_today = !r.paired || (now && r.Today(*now));
  const auto shown_count = current_today ? state.tasks.size() : 0;
  if (task_page >= shown_count) task_page = 0;
  const int percent = focus.has_session && focus.planned_minutes > 0
      ? int(100 - focus.remaining_ms * 100 / (int64_t(focus.planned_minutes) * 60000)) : 0;
  if (lv_bar_get_value(progress) != percent) lv_bar_set_value(progress, percent, LV_ANIM_OFF);
  Text(state_label, due ? "时间到啦" : focus.running ? "专注中" : focus.has_session ? "已暂停" :
       !current_today ? "正在获取今日任务" : shown_count == 0 ? "今天还没有任务" : "选择一个任务开始");
  Text(feedback_label, !r.ready ? "学习记录暂不可用" : !now ? "正在等待设备时间" :
       r.confirming && !*r.feedback ? "请在此屏幕确认完成" :
       r.upload_blocked ? "学习记录需要检查" :
       r.records_pending && !*r.feedback ? "记录已保存在设备，等待同步" : r.feedback);
  Text(lv_obj_get_child(primary, 0), focus.running ? "暂停" : focus.has_session ? "继续" : "开始专注");
  const bool selected_ready = current_today &&
      std::any_of(state.tasks.begin(), state.tasks.end(), [&](const auto& item) {
        return item.task_id == r.selection && item.status == domain::TaskStatus::Ready;
      });
  Show(primary, r.ready && now && !r.confirming && (focus.has_session || selected_ready));
  Show(finish, r.ready && now && focus.has_session && !r.confirming);
  Show(confirm, r.confirming && now);
  Show(cancel, r.confirming);
  Show(next_tasks, shown_count > 2 && !r.confirming);
  for (int i = 0; i < 2; ++i) {
    const auto index = task_page + i;
    Show(task[i], index < shown_count);
    if (index >= shown_count) continue;
    const auto& item = state.tasks[index];
    auto title = std::string(DisplayTaskTitle(item, !r.paired));
    if (item.status == domain::TaskStatus::Completed) title += "（已完成）";
    const bool selected = (focus.has_session ? focus.task_id : r.selection) == item.task_id;
    Color(task[i], selected ? kMint : kWhite);
    lv_obj_set_style_border_width(task[i], selected ? 3 : 0, LV_PART_MAIN);
    lv_obj_set_style_border_color(task[i], lv_color_hex(0x468675), LV_PART_MAIN);
    Show(lv_obj_get_child(task[i], 1), selected);
    Text(lv_obj_get_child(task[i], 0), title.c_str());
  }
  lvgl_port_unlock();
}

void Handle(Tap tap) {
  if (!runtime) return;
  auto& r = *runtime;
  if (tap == Tap::Close) {
    r.commands.cancelConfirmation();
    r.confirming = r.voice_confirmation = false;
    return;
  }
  if (Claw4TimerPreviewIsRinging()) return;
  if (r.paired) r.RefreshConnection();
  if (tap == Tap::Open) {
    if (lvgl_port_lock(100)) {
      Claw4PreviewOpen(PreviewPage::Learning);
      lvgl_port_unlock();
    }
  } else if (tap == Tap::ShowAccelerator) {
    r.learning_open = true;
    r.show_accelerator = r.paired;
    if (r.paired && !r.accel.busy()) {
      DispatchAcceleratorSpec(r, r.accel.openToday());
    }
  } else if (r.ready) {
    const auto& state = r.coordinator.state();
    const auto now = Claw4TimerPreviewTrustedTime();
    const bool current_today = !r.paired || (now && r.Today(*now));
    if (tap == Tap::Next && current_today) {
      task_page = task_page + 2 < state.tasks.size() ? task_page + 2 : 0;
    } else if (tap == Tap::SelectFirst || tap == Tap::SelectSecond) {
      const auto index = task_page + (tap == Tap::SelectSecond);
      if (current_today && !r.confirming && !state.active_session && index < state.tasks.size()) {
        r.selection = state.tasks[index].task_id;
        r.feedback = "";
      }
    } else if (tap == Tap::Cancel) {
      r.commands.cancelConfirmation();
      r.confirming = r.voice_confirmation = false;
      r.feedback = "";
    } else if (now && tap == Tap::Confirm && r.confirming) {
      const auto reply = r.commands.confirmFromTouch(r.TouchBinding(), r.context(*now), now);
      r.confirming = reply.status == Status::StorageError;
      if (!r.confirming) r.voice_confirmation = false;
      r.feedback = reply.status == Status::Applied ? "任务已保存在设备" :
                   r.confirming ? "保存失败，请再次确认" : "确认已过期";
      ESP_LOGI(kTag, "LOCAL_CONFIRM outcome=%d", int(reply.status));
    } else if (now && !r.confirming && (state.active_session || current_today) &&
               (tap == Tap::StartPause || tap == Tap::Finish)) {
      const auto task_id = state.active_session ? state.active_session->task_id : r.selection;
      auto status = Status::InvalidState;
      if (tap == Tap::Finish) {
        const application::LearningVoiceRequest request{
            Id("tap"), 1, Kind::CompleteRequest, task_id, {}, *now + 60000};
        status = r.commands.execute(request, r.TouchBinding(), r.context(*now), now, {}, {}).status;
      } else {
        domain::Intent intent = domain::Intent::StartTask;
        std::optional<domain::SessionId> session_id;
        if (state.active_session) {
          session_id = state.active_session->session_id;
          intent = state.active_session->status == domain::SessionStatus::Running
              ? domain::Intent::Pause : domain::Intent::Resume;
        }
        const auto result = r.coordinator.dispatchIntent({intent, task_id, session_id}, r.context(*now));
        if (result.ok) status = Status::Applied;
        else if (result.intent_result == domain::IntentResult::PersistFailed) status = Status::StorageError;
      }
      r.confirming = status == Status::ConfirmationRequired;
      r.feedback = status == Status::Applied || r.confirming ? "" :
          status == Status::StorageError ? "保存失败，请重试" : "该任务当前不可用";
      ESP_LOGI(kTag, "LOCAL_ACTION tap=%d outcome=%d", int(tap), int(status));
    }
  }
  Refresh();
}

#ifdef CONFIG_CAMERA_OV2710
void OpenPhoto();
#endif
void HandleAcceleratorAction(v6::AcceleratorUiAction act) {
  if (!runtime) return;
  auto& r = *runtime;
  if (act == v6::AcceleratorUiAction::CloseLearningPanel) {
    r.learning_open = false;
    r.commands.cancelConfirmation();
    r.confirming = r.voice_confirmation = false;
    return;
  }
  if (Claw4TimerPreviewIsRinging()) return;
  if (act == v6::AcceleratorUiAction::SwitchToFocusTasks) {
    r.show_accelerator = false;
    Refresh();
    return;
  }
  std::optional<accelerator::AsyncRequestSpec> spec;
  using Act = v6::AcceleratorUiAction;
  switch (act) {
    case Act::OpenPhoto:
#ifdef CONFIG_CAMERA_OV2710
      OpenPhoto();
#endif
      return;
    case Act::ChooseStudent: r.accel.showStudents(); break;
    case Act::MoreStudents: r.accel.nextStudents(); break;
    case Act::Student0:
    case Act::Student1:
    case Act::Student2:
      spec = r.accel.selectStudent(static_cast<int>(act) - static_cast<int>(Act::Student0));
      break;
    case Act::DemoSeven: spec = r.accel.selectDemo(7); break;
    case Act::DemoEight: spec = r.accel.selectDemo(8); break;
    case Act::DemoNine: spec = r.accel.selectDemo(9); break;
    case Act::BackToHome:
      spec = r.accel.goBack();
      break;
    case Act::Refresh:
      if ((r.accel.mode() == accelerator::ScreenMode::Cards &&
           !r.accel.currentCard().has_value() &&
           r.accel.errorKind() == accelerator::ErrorKind::None) ||
          (r.accel.mode() == accelerator::ScreenMode::Questions &&
           !r.accel.currentQuestion().has_value() &&
           r.accel.errorKind() == accelerator::ErrorKind::None)) {
        spec = r.accel.openToday();
      } else {
        spec = r.accel.refreshCurrent();
      }
      break;
    case Act::OpenReview:
      spec = r.accel.openReview(false);
      ESP_LOGI(kTag, "REVIEW_FIRST hit=%d", int(r.accel.reviewHit()));
      break;
    case Act::NextReview:
      spec = r.accel.openReview(true);
      ESP_LOGI(kTag, "REVIEW_PREFETCH hit=%d", int(r.accel.reviewHit()));
      break;
    case Act::OpenCards:
      spec = r.accel.openCards(r.accel.subjectFilter());
      break;
    case Act::OpenQuestions:
      spec = r.accel.openQuestions(r.accel.subjectFilter());
      break;
    case Act::OpenMonth: r.accel.openMonth(); break;
    case Act::OpenCheckin:
      spec = r.accel.openCheckin();
      break;
    case Act::SubjectAll:
      spec = r.accel.selectSubject("");
      break;
    case Act::SubjectPrev:
      spec = r.accel.selectSubject(v6::StepSubjectFilter(r.accel, -1));
      break;
    case Act::SubjectNext:
      spec = r.accel.selectSubject(v6::StepSubjectFilter(r.accel, 1));
      break;
    case Act::FlipCard:
      r.accel.flipCard();
      break;
    case Act::RateAgain:
      spec = r.accel.rateCard(accelerator::CardRating::Again);
      break;
    case Act::RateHard:
      spec = r.accel.rateCard(accelerator::CardRating::Hard);
      break;
    case Act::RateGood:
      spec = r.accel.rateCard(accelerator::CardRating::Good);
      break;
    case Act::RateEasy:
      spec = r.accel.rateCard(accelerator::CardRating::Easy);
      break;
    case Act::Option0:
    case Act::Option1:
    case Act::Option2:
    case Act::Option3: {
      const int choice = static_cast<int>(act) - static_cast<int>(Act::Option0);
      // Accepted selections have already been painted by the click callback.
      // Reconcile a stale click with authoritative session state on rejection.
      if (r.accel.chooseOption(choice)) return;
      break;
    }
    case Act::SubmitOrNextQuestion:
      spec = r.accel.submitOrNextQuestion();
      break;
    case Act::PromptOffline0:
    case Act::PromptOffline1:
    case Act::PromptOffline2: case Act::PromptOffline3: {
      const std::size_t idx = static_cast<std::size_t>(act) -
                              static_cast<std::size_t>(Act::PromptOffline0);
      if (r.accel.summary().has_value() &&
          idx < r.accel.summary()->offline.size()) {
        r.accel.promptCheckin(r.accel.summary()->offline[idx].id);
      }
      break;
    }
    case Act::ConfirmCheckinDefault:
      spec = r.accel.confirmCheckin(accelerator::MathCheckinMode::None);
      break;
    case Act::ConfirmCheckinMathNormal:
      spec = r.accel.confirmCheckin(accelerator::MathCheckinMode::Normal);
      break;
    case Act::ConfirmCheckinMathHard:
      spec = r.accel.confirmCheckin(accelerator::MathCheckinMode::Hard);
      break;
    case Act::CancelCheckinPrompt:
      r.accel.cancelCheckinPrompt();
      break;
    case Act::SwitchToFocusTasks:
    case Act::CloseLearningPanel:
      break;
  }
  DispatchAcceleratorSpec(r, std::move(spec));
  Refresh();
}

void HandleAcceleratorComplete(const v6::AcceleratorAsyncResult& res) {
  if (!runtime) return;
  auto& r = *runtime;
  std::optional<accelerator::AsyncRequestSpec> follow_up;
  if (res.kind == accelerator::AsyncOpKind::FetchToday) {
    const bool accepted = r.accel.completeToday(res.seq, res.outcome,
                                                 res.summary ? &*res.summary : nullptr);
    if (accepted && res.outcome.ok() && r.learning_open && r.show_accelerator &&
        r.accel.mode() == accelerator::ScreenMode::Today) follow_up = r.accel.prefetchReview();
  } else if (res.kind == accelerator::AsyncOpKind::FetchCard ||
             res.kind == accelerator::AsyncOpKind::FetchQuestion) {
    const bool foreground = r.accel.busy();
    const bool accepted = r.accel.completeLesson(res.seq, res.outcome,
                                                  res.lesson ? &*res.lesson : nullptr);
    if (accepted && foreground && res.outcome.ok() && res.kind == accelerator::AsyncOpKind::FetchCard)
      follow_up = r.accel.prefetchReview();
  } else {
    r.accel.completeWrite(res.seq, res.outcome,
                          res.write_res ? &*res.write_res : nullptr, follow_up);
  }
  DispatchAcceleratorSpec(r, std::move(follow_up));
  Refresh();
}

void Surface(lv_obj_t* obj, uint32_t color, int radius) {
  lv_obj_set_style_bg_color(obj, lv_color_hex(color), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(obj, radius, LV_PART_MAIN);
  lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
  lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}
lv_obj_t* Label(lv_obj_t* parent, const char* title, int x, int y, uint32_t color, bool large = false) {
  auto* label = lv_label_create(parent);
  lv_label_set_text(label, title);
  lv_obj_set_pos(label, x, y);
  lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
  Claw4UiSetTextSize(label, large ? 320 : 256);
  return label;
}
lv_obj_t* Button(lv_obj_t* parent, const char* title, Tap tap,
                 int x, int y, int width, int height, uint32_t color, bool large = false) {
  auto* button = lv_button_create(parent);
  Surface(button, color, 18);
  lv_obj_set_pos(button, x, y);
  lv_obj_set_size(button, width, height);
  lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_PRESSED);
  lv_obj_center(Label(button, title, 0, 0, kInk, large));
  lv_obj_add_event_cb(button, [](lv_event_t* e) {
    const auto tap = static_cast<Tap>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    // LVGL owns the display lock here. Hide the page before queuing business work.
    if (tap == Tap::Close) Claw4PreviewClose(PreviewPage::Learning);
    Application::GetInstance().Schedule([tap] { Handle(tap); });
  }, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(tap)));
  return button;
}
#ifdef CONFIG_CAMERA_OV2710
namespace camera_ui {
using P=photo::Phase;
lv_obj_t *root=nullptr,*image,*msg,*main_btn,*mode,*retry,*main_text,*mode_text;
lv_image_dsc_t pixels{};
bool closing=false;
P shown=P::Idle;
uint32_t shown_at=0;
uint32_t sample_at=0, frames=0;
void begin(){
  const bool warm=photo::running.exchange(true);
  if(warm && photo::stop) return;
  shown=P::Idle;
  photo::slots.ready=false;
  memset(photo::preview,0,3*photo::width*photo::height*2);
  frames=sample_at=0;
  Show(main_btn,false);
  Show(retry,false);
  photo::failure="相机未启动，请重试";
  photo::jpeg.clear();
  photo::stop=false;
  photo::phase=P::Starting;
  Show(image,false);
  if(!warm) photo::start();
}
void tick(lv_timer_t* timer){
  const auto phase=photo::phase.load();
  if(!lv_obj_is_visible(root) || Claw4TimerPreviewIsRinging()) closing=true;
  if(closing){
    photo::stop=true;
    if(photo::running || phase==P::Queued || phase==P::Sending) return;
    lv_timer_delete(timer);
    lv_obj_delete(root);
    root=nullptr;
    photo::clear();
    if(photo::saved_any) Application::GetInstance().Schedule([]{
      HandleAcceleratorAction(v6::AcceleratorUiAction::Refresh);
    });
    return;
  }
  if(phase==P::Live || (phase==P::Frozen && shown!=phase)){
    bool fresh;
    {
      std::lock_guard guard(photo::preview_lock);
      fresh=photo::slots.acquire();
      if(fresh) pixels.data=reinterpret_cast<const uint8_t*>(photo::preview)+
          photo::slots.front*pixels.data_size;
    }
    if(fresh) {
      lv_obj_invalidate(image);
      Show(image,true);
      if(!sample_at) sample_at=lv_tick_get();
      ++frames;
      if(lv_tick_elaps(sample_at)>=3000) {
        ESP_LOGI(kTag,"CAMERA_DIAGNOSTIC preview_updates=%u elapsed_ms=%u",
                 unsigned(frames),unsigned(lv_tick_elaps(sample_at)));
        frames=0;
        sample_at=lv_tick_get();
      }
    }
  }
  // Release the idle sensor without losing the frozen JPEG or upload result.
  if(shown==phase && (phase==P::Frozen || phase==P::Retry || phase==P::Saved ||
                     phase==P::Conflict || phase==P::Full) && lv_tick_elaps(shown_at)>=90000)
      photo::stop=true;
  if(shown==phase || (phase==P::Failed && photo::running)) return;
  shown=phase;
  shown_at=lv_tick_get();
  Show(main_btn,phase==P::Live || phase==P::Frozen || phase==P::Retry || phase==P::Saved);
  Show(mode,phase==P::Live || phase==P::Starting);
  Show(retry,phase==P::Frozen || phase==P::Failed || phase==P::Retry);
  lv_label_set_text(mode_text,photo::page?"整页模式":"单题模式");
  lv_label_set_text(main_text,phase==P::Live?"拍照":phase==P::Retry?"重新上传":phase==P::Saved?"继续拍照":"确认上传");
  lv_label_set_text(msg,phase==P::Starting?"正在打开相机":phase==P::Live?"对准题目，保持画面清晰":
    phase==P::Snap?"请拿稳，正在选取清晰照片":phase==P::Frozen && photo::quality==photo::Quality::Dark?"光线太暗，建议补光重拍":
    phase==P::Frozen && photo::quality==photo::Quality::Motion?"画面有移动，建议拿稳重拍":
    phase==P::Frozen && photo::quality==photo::Quality::Glare?"纸面反光，请调整角度重拍":
    phase==P::Frozen && photo::quality==photo::Quality::LowDetail?"文字可能不清晰，建议调整距离重拍":
    phase==P::Frozen?"确认学生和照片后，上传到家庭错题箱":
    phase==P::Failed?photo::failure:phase==P::Saved?"已保存到待整理，可继续拍照":
    phase==P::Full?"待整理已满，请先整理再拍摄":
    phase==P::Retry && (photo::upload_code==404 || photo::upload_code==405)?"家庭拍照服务尚未开启":
    phase==P::Retry && photo::upload_code==413?"照片过大，请重拍":
    phase==P::Retry && photo::upload_code==401?"授权失效，请返回同步":
    phase==P::Retry?"上传未确认，请检查网络和服务":phase==P::Conflict?"档案已变化，请返回刷新":"正在上传，请稍候");
  lv_obj_align(msg,LV_ALIGN_TOP_MID,0,508);
}
void click(lv_event_t* e){
  auto* b=lv_event_get_target_obj(e);
  auto p=photo::phase.load();
  if(closing) return;
  if(b==mode && (p==P::Live || p==P::Starting)) { photo::page=!photo::page; shown=P::Idle; }
  else if(b==main_btn){
    // Never interpret a double tap on the shutter as upload consent.
    if(shown!=p || (p!=P::Live && lv_tick_elaps(shown_at)<600)) return;
    if(p==P::Live) photo::phase.compare_exchange_strong(p,P::Snap);
    else if(p==P::Saved) begin();
    else if(p==P::Frozen || p==P::Retry) photo::phase=P::Queued;
  }else if(b==retry){
    if(p==P::Frozen || p==P::Failed || p==P::Retry) begin();
  }else if(p!=P::Queued && p!=P::Sending) closing=true;
}
lv_obj_t* button(int x,int y,int w,const char* text,uint32_t bg,lv_obj_t** out=nullptr){
  auto* b=lv_button_create(root);
  Surface(b,bg,22); lv_obj_set_size(b,w,86); lv_obj_set_pos(b,x,y);
  auto* l=Label(b,text,0,0,kInk,true);
  lv_obj_center(l); if(out) *out=l;
  lv_obj_add_event_cb(b,click,LV_EVENT_CLICKED,nullptr);
  return b;
}
} // namespace camera_ui
void OpenPhoto(){
  using namespace camera_ui;
  const auto& sum=runtime->accel.summary();
  if(!photo::start || !sum || runtime->accel.students().empty() || runtime->accel.writeUncertain() || !sum->version().valid() ||
     runtime->accel.busy() || !runtime->backend_authorized || !lvgl_port_lock(300)) return;
  if(root || !lv_obj_is_visible(host_panel)){lvgl_port_unlock();return;}
  auto size=photo::width*photo::height*2;
  photo::preview=static_cast<uint16_t*>(heap_caps_aligned_alloc(128,3*size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(!photo::preview){
    auto* notice=Label(host_panel,"内存不足，请稍后再试",0,0,kInk,true);
    lv_obj_center(notice);
    lv_obj_delete_delayed(notice,2500);
    lvgl_port_unlock();return;
  }
  photo::student=sum->student; photo::name=sum->name;
  photo::today=sum->today; photo::revision=sum->revision;
  photo::page=false; closing=false;
  photo::saved_any=false;
  root=lv_obj_create(host_panel); Surface(root,kPaper,0); lv_obj_set_size(root,720,720);
  auto* title=Label(root,("拍照录题 · "+photo::name).c_str(),40,44,kInk,true);
  lv_obj_set_width(title,408); lv_label_set_long_mode(title,LV_LABEL_LONG_MODE_DOTS);
  mode=button(458,20,222,"单题模式",kMint,&mode_text);
  pixels={};
  pixels.header.magic=LV_IMAGE_HEADER_MAGIC;
  pixels.header.cf=LV_COLOR_FORMAT_RGB565;
  pixels.header.w=photo::width; pixels.header.h=photo::height;
  pixels.header.stride=photo::width*2;
  pixels.data_size=size; pixels.data=reinterpret_cast<uint8_t*>(photo::preview);
  image=lv_image_create(root); lv_image_set_src(image,&pixels); lv_obj_set_pos(image,40,122);
  msg=Label(root,"正在打开相机",30,508,kInk);
  lv_obj_set_width(msg,660);
  lv_obj_set_style_text_align(msg,LV_TEXT_ALIGN_CENTER,0);
  button(40,582,154,"返回",kLilac);
  retry=button(208,582,156,"重拍",kMint);
  main_btn=button(378,582,302,"拍照",0xFFCF80,&main_text);
  Show(retry,false); Show(main_btn,false);
  lv_timer_create(tick,33,nullptr);
  begin();
  lvgl_port_unlock();
}
#endif
}  // namespace

void Claw4LearningPreviewSetup(lv_obj_t* parent) {
  Claw4LearningPairingBegin();
  if (host_panel || !lvgl_port_lock(1000)) return;
  auto* entry = Claw4UiShortcut(parent, 370, "学习打卡", study_art::Icon::Reader);
#ifdef CLAW4_FAMILY_SMOKE
  smoke_entry = entry;
#endif
  lv_obj_add_event_cb(entry, [](lv_event_t*) {
    ESP_LOGI(kTag, "LEARNING_ENTRY");
    Application::GetInstance().Schedule([] { Handle(Tap::ShowAccelerator); });
    Claw4PreviewOpen(PreviewPage::Learning);
  }, LV_EVENT_CLICKED, nullptr);

  host_panel = lv_obj_create(Claw4PreviewPanelHost());
  lv_obj_remove_style_all(host_panel);
  lv_obj_set_size(host_panel, 720, 720);
  lv_obj_center(host_panel);
  lv_obj_remove_flag(host_panel, LV_OBJ_FLAG_SCROLLABLE);

  v6::BuildAcceleratorLvglView(
      host_panel, accel_widgets,
      {[](v6::AcceleratorUiAction act) {
        if (act == v6::AcceleratorUiAction::CloseLearningPanel) {
          Claw4PreviewClose(PreviewPage::Learning);
        }
        const auto clicked = esp_timer_get_time();
        Application::GetInstance().Schedule([act, clicked] {
          const auto start = esp_timer_get_time();
          HandleAcceleratorAction(act);
          using A = v6::AcceleratorUiAction;
          if (act >= A::Option0 && act <= A::SubmitOrNextQuestion)
            ESP_LOGI(kTag, "QUIZ_UI action=%s queue_us=%lld handler_us=%lld",
                     act == A::SubmitOrNextQuestion ? "submit_or_next" : "select",
                     static_cast<long long>(start-clicked),
                     static_cast<long long>(esp_timer_get_time()-start));
        });
      }},
      [](lv_obj_t* lbl, int scale) { Claw4UiSetTextSize(lbl, scale); });

  panel = lv_obj_create(host_panel);
  Surface(panel, kPaper, 32);
  lv_obj_set_size(panel, 648, 566);
  lv_obj_center(panel);
  lv_obj_set_pos(Claw4UiAddIcon(panel, MATERIAL_SYMBOLS_EDIT_SQUARE, 0x326C5D), 28, 25);
  Label(panel, "学习时间", 74, 22, kInk, true);
  subtitle = Label(panel, "本地预览 · 示例任务", 29, 67, kMuted);
  accel_switch_btn = Button(panel, "题卡打卡", Tap::ShowAccelerator, 356, 14, 122, 70, kMint);
  Button(panel, "关闭", Tap::Close, 488, 14, 132, 70, kLilac);
  task[0] = Button(panel, "数学热身", Tap::SelectFirst, 28, 111, 592, 60, kMint);
  task[1] = Button(panel, "阅读休息", Tap::SelectSecond, 28, 183, 592, 60, kWhite);
  for (auto* button : task) {
    auto* label = lv_obj_get_child(button, 0);
    lv_obj_set_width(label, 490);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);
    lv_obj_align(Claw4UiAddIcon(button, MATERIAL_SYMBOLS_CHECK_CIRCLE, 0x326C5D), LV_ALIGN_RIGHT_MID, -17, 0);
  }
  next_tasks = Button(panel, "更多", Tap::Next, 520, 418, 100, 48, kLilac);
  auto* card = lv_obj_create(panel);
  Surface(card, kLilac, 24);
  lv_obj_set_pos(card, 28, 260);
  lv_obj_set_size(card, 592, 145);
  state_label = Label(card, "选择一个任务开始", 25, 13, kInk, true);
  counter = Label(card, "--:--", 24, 50, kInk, true);
  lv_obj_set_style_text_font(counter, &font_noto_sans_basic_30_4, LV_PART_MAIN);
  lv_obj_set_style_transform_scale_x(counter, 390, LV_PART_MAIN);
  lv_obj_set_style_transform_scale_y(counter, 390, LV_PART_MAIN);
  progress = lv_bar_create(card);
  lv_obj_set_pos(progress, 25, 112);
  lv_obj_set_size(progress, 542, 10);
  lv_obj_set_style_bg_color(progress, lv_color_hex(0xD2C3E5), LV_PART_MAIN);
  lv_obj_set_style_bg_color(progress, lv_color_hex(0x468675), LV_PART_INDICATOR);
  feedback_label = Label(panel, "", 29, 422, kMuted);
  lv_obj_set_width(feedback_label, 466);
  lv_label_set_long_mode(feedback_label, LV_LABEL_LONG_DOT);
  primary = Button(panel, "开始专注", Tap::StartPause, 28, 483, 288, 62, kMint, true);
  finish = Button(panel, "完成任务", Tap::Finish, 332, 483, 288, 62, kWhite, true);
  confirm = Button(panel, "确认完成", Tap::Confirm, 28, 483, 288, 62, kMint, true);
  cancel = Button(panel, "继续学习", Tap::Cancel, 332, 483, 288, 62, kWhite, true);
  Claw4PreviewRegister(PreviewPage::Learning, host_panel);
  lv_timer_create([](lv_timer_t*) {
    static unsigned previous = 0;
    const auto remaining = static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr));
    if (!previous || remaining < previous) {
      ESP_LOGI(kTag, "LVGL_STACK_MIN=%u", remaining);
      previous = remaining;
    }
  }, 5000, nullptr);
  lv_timer_create([](lv_timer_t*) {
    if (refresh_pending.exchange(true)) return;
    Application::GetInstance().Schedule([] {
      if (!runtime && !Claw4LearningPairingPending()) {
        runtime = std::make_unique<Runtime>();
        auto& r = *runtime;
        if (r.paired && r.ready) {
          r.worker_started = v6::StartLearningTodayWorker(r.pairing, [](v6::LearningTodayUpdate update) {
            runtime->ApplyToday(std::move(update));
          }, [](application::SyncRequestEnvelope sent, sync::SyncClient::Response result) {
            runtime->UploadFinished(std::move(sent), std::move(result));
          }, HandleAcceleratorComplete);
          if (!r.worker_started) r.feedback = "任务同步暂不可用";
          v6::RegisterLearningVoiceTool(r.commands, v6::CreateLearningVoiceSigner(std::move(r.pairing.device_secret)),
              []() -> std::optional<v6::LearningVoiceCallContext> {
                auto& current = *runtime;
                current.RefreshConnection();
                const auto now = Claw4TimerPreviewTrustedTime();
                if (!current.backend_authorized || !now || !current.voice_epoch ||
                    Claw4TimerPreviewIsRinging()) return std::nullopt;
                return v6::LearningVoiceCallContext{
                    {current.identity.device_id, current.identity.child_id, current.voice_epoch},
                    current.voice_connection, current.context(*now), now, current.Today(*now), {}};
              }, [] {
                runtime->confirming = runtime->voice_confirmation = true;
                runtime->feedback = "";
                Handle(Tap::Open);
              });
        }
      }
      Refresh();
      refresh_pending.store(false);
    });
  }, 500, nullptr);
  lvgl_port_unlock();
}
#endif
