#pragma once

#include <cstdint>
#include <lvgl.h>

void Claw4TimerPreviewSetupUI(lv_obj_t* parent);
void Claw4TimerPreviewStart();
bool Claw4IdleClockTime(int64_t& epoch_ms);
// Call only after the fixed LAN OTA response has validated server_time.
void Claw4TimerPreviewAcceptTime(int64_t epoch_ms);
#ifdef CLAW4_LEARNING_PREVIEW
#include <optional>
std::optional<int64_t> Claw4TimerPreviewTrustedTime();
void Claw4TimerPreviewAcceptBackendTime(int64_t epoch_ms, int64_t uncertainty_ms);
bool Claw4TimerPreviewIsRinging();
#endif
