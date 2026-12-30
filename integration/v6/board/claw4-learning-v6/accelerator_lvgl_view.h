// Native LVGL 720x720 view for the Claw4 Learning Accelerator v1 screen.
//
// Designed so the EXACT same LVGL widget tree and touch callbacks compile both:
//   1) inside the ESP32-P4 V6 board overlay (`learning_preview.cc`), and
//   2) inside the 720x720 Host LVGL verification harness (for pixel screenshots,
//      touch navigation assertions, memory footprint, and latency measurement).
#pragma once

#include <lvgl.h>
#include <cstdint>
#include <functional>
#include <string>

#include "accelerator/accelerator_session.h"

namespace claw4::v6 {

enum class AcceleratorUiAction : uint8_t {
  BackToHome = 0,
  Refresh,
  OpenReview, NextReview, OpenPhoto,
  OpenCards,
  OpenQuestions,
  OpenCheckin, OpenMonth,
  SubjectAll,
  SubjectPrev,
  SubjectNext,
  FlipCard,
  RateAgain,
  RateHard,
  RateGood,
  RateEasy,
  Option0,
  Option1,
  Option2,
  Option3,
  SubmitOrNextQuestion,
  PromptOffline0,
  PromptOffline1,
  PromptOffline2,
  PromptOffline3,
  ConfirmCheckinDefault,
  ConfirmCheckinMathNormal,
  ConfirmCheckinMathHard,
  CancelCheckinPrompt,
  SwitchToFocusTasks,
  CloseLearningPanel,
  DemoSeven, DemoEight, DemoNine,
  ChooseStudent, Student0, Student1, Student2, MoreStudents,
};

struct AcceleratorLvglCallbacks {
  // Invoked from LVGL `LV_EVENT_CLICKED`. On device, `CloseLearningPanel` hides
  // the panel immediately under the LVGL lock and schedules the remaining work
  // onto the Application task so LVGL never waits on network or JSON.
  std::function<void(AcceleratorUiAction)> on_action;
};

struct AcceleratorLvglWidgets {
  lv_obj_t* root = nullptr;
  // Top header bar
  lv_obj_t* nav_btn = nullptr;
  lv_obj_t* nav_label = nullptr;
  lv_obj_t* title_label = nullptr;
  lv_obj_t* coins_badge = nullptr;
  lv_obj_t* coins_label = nullptr;
  lv_obj_t* close_btn = nullptr;

  // Error / loading / empty state card
  lv_obj_t* reconnect = nullptr;
  lv_obj_t* switch_student = nullptr;
  lv_obj_t* switch_label = nullptr;
  lv_obj_t* picker = nullptr;
  lv_obj_t* student_rows[3]{};
  lv_obj_t* student_names[3]{};
  lv_obj_t* more_students = nullptr;
  lv_obj_t* status_box = nullptr;
  lv_obj_t* status_title = nullptr;
  lv_obj_t* status_detail = nullptr;
  lv_obj_t* status_action_btn = nullptr;
  lv_obj_t* status_action_label = nullptr;

  // 1) Today overview view
  lv_obj_t* today_view = nullptr;
  lv_obj_t* month = nullptr;
  lv_obj_t* month_title = nullptr;
  lv_obj_t* month_count = nullptr;
  lv_obj_t* month_days[31]{};
  lv_obj_t* hero_card = nullptr;
  lv_obj_t* hero_date = nullptr;
  lv_obj_t* hero_heading = nullptr;
  lv_obj_t* hero_sub = nullptr;
  lv_obj_t* demo_buttons[3]{};
  lv_obj_t* hero_bar = nullptr;
  lv_obj_t* cards_tile = nullptr;
  lv_obj_t* cards_tile_count = nullptr;
  lv_obj_t* cards_tile_bar = nullptr;
  lv_obj_t* questions_tile = nullptr;
  lv_obj_t* questions_tile_count = nullptr;
  lv_obj_t* questions_tile_bar = nullptr;
  lv_obj_t* checkin_banner = nullptr;
  lv_obj_t* checkin_streak_label = nullptr;

  // Shared subject filter bar for Cards & Questions
  lv_obj_t* lesson_bar = nullptr;
  lv_obj_t* subj_all_btn = nullptr;
  lv_obj_t* subj_prev_btn = nullptr;
  lv_obj_t* subj_label = nullptr;
  lv_obj_t* subj_next_btn = nullptr;
  lv_obj_t* lesson_progress_label = nullptr;

  // 2) Flashcards view
  lv_obj_t* cards_view = nullptr;
  lv_obj_t* card_paper = nullptr;
  lv_obj_t* card_meta = nullptr;
  lv_obj_t* card_front = nullptr;
  lv_obj_t* card_divider = nullptr;
  lv_obj_t* card_back = nullptr;
  lv_obj_t* photo_entry = nullptr;
  lv_obj_t* review_entry = nullptr;
  lv_obj_t* review_next = nullptr;
  lv_obj_t* flip_label = nullptr;
  lv_obj_t* flip_btn = nullptr;
  lv_obj_t* rate_row = nullptr;
  lv_obj_t* rate_btns[4]{};
  lv_obj_t* rate_labels[4]{};

  // 3) Multiple-choice Questions view
  lv_obj_t* questions_view = nullptr;
  lv_obj_t* q_scroll = nullptr;
  lv_obj_t* q_meta = nullptr;
  lv_obj_t* q_stem = nullptr;
  lv_obj_t* q_explain_box = nullptr;
  lv_obj_t* q_explain_title = nullptr;
  lv_obj_t* q_explain_body = nullptr;
  lv_obj_t* q_opt_btns[4]{};
  lv_obj_t* q_opt_labels[4]{};
  lv_obj_t* q_submit_btn = nullptr;
  lv_obj_t* q_submit_label = nullptr;

  // 4) Daily Check-in view
  lv_obj_t* checkin_view = nullptr;
  lv_obj_t* chk_header_title = nullptr;
  lv_obj_t* chk_earned_label = nullptr;
  lv_obj_t* chk_core_rows[2]{};
  lv_obj_t* chk_core_labels[2]{};
  lv_obj_t* chk_core_counts[2]{};
  lv_obj_t* chk_offline_rows[4]{};
  lv_obj_t* chk_offline_titles[4]{};
  lv_obj_t* chk_offline_status[4]{};
  lv_obj_t* chk_hint_label = nullptr;
  lv_obj_t* chk_dialog = nullptr;
  lv_obj_t* chk_dialog_title = nullptr;
  lv_obj_t* chk_dialog_desc = nullptr;
  lv_obj_t* chk_confirm_default_btn = nullptr;
  lv_obj_t* chk_confirm_math_normal_btn = nullptr;
  lv_obj_t* chk_confirm_math_hard_btn = nullptr;
  lv_obj_t* chk_cancel_btn = nullptr;
};

#ifdef CLAW4_FAMILY_SMOKE
// Diagnostic build only. No raw input, POST buttons, pairing or NVS access.
struct FamilySmoke {
  int step = 0;
  bool failed = false;
  bool done() const { return step == 13; }
  bool eligible(const accelerator::AcceleratorSession& session) const;
  void advance(AcceleratorLvglWidgets& w, const accelerator::AcceleratorSession& session);
};
#endif

using TextStylerFn = void (*)(lv_obj_t* label, int scale);

void BuildAcceleratorLvglView(lv_obj_t* parent, AcceleratorLvglWidgets& w,
                              AcceleratorLvglCallbacks callbacks,
                              TextStylerFn style_text);

// Must be called while holding the LVGL lock.
void PaintQuestionChoice(AcceleratorLvglWidgets& w, int selected);
void RenderAcceleratorLvglView(AcceleratorLvglWidgets& w,
                               const accelerator::AcceleratorSession& session,
                               bool show_focus_switch = true);

// Helper to step previous/next/all subject from session's available subjects list.
std::string StepSubjectFilter(const accelerator::AcceleratorSession& session,
                              int direction);

}  // namespace claw4::v6
