#pragma once
#include "photo_pixels.h"
#include <atomic>
#include <string>
#include <mutex>
#include <esp_heap_caps.h>
namespace photo {
enum class Phase { Idle, Starting, Live, Snap, Frozen, Failed, Queued, Sending, Saved, Full, Conflict, Retry };
inline std::atomic<Phase> phase{Phase::Idle};
inline std::atomic<bool> stop{false}, running{false};
inline constexpr size_t limit=1024*1024;
inline constexpr int width=640, height=360;
inline std::mutex preview_lock;
inline PreviewSlots slots;
inline uint16_t* preview=nullptr;
inline std::string jpeg, student, today, name;
inline int64_t revision;
inline std::atomic<int> upload_code{0};
inline bool page=false;
inline std::atomic<bool> saved_any{false};
inline Quality quality=Quality::Good;
// Written by the worker before publishing Failed. Only point to static text.
inline const char* failure="相机未启动，请重试";
inline void (*start)()=nullptr;
inline void clear(){
    std::string().swap(jpeg);
    if(preview) heap_caps_free(preview);
    preview=nullptr;
    slots={};
    phase=Phase::Idle;
}
} // namespace photo
