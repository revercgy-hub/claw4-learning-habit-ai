#include "accelerator_lvgl_view.h"
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#include "study_art.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace claw4::v6 {
namespace {

using namespace claw4::accelerator;

constexpr uint32_t kPaper = 0xF3F9F7;
constexpr uint32_t kWhite = 0xFFFFFF;
constexpr uint32_t kInk = 0x1E3735;
constexpr uint32_t kMuted = 0x56706D;
constexpr uint32_t kTeal = 0x08756A;
constexpr uint32_t kTealDark = 0x08574F;
constexpr uint32_t kMint = 0xD8F3EA;
constexpr uint32_t kMintSoft = 0xE6F7EF;
constexpr uint32_t kLilac = 0xE7E7FD;
constexpr uint32_t kAmber = 0xFFF0C9;
constexpr uint32_t kRose = 0xFADCD9;
constexpr uint32_t kBorder = 0xC8DCD6;

struct CallbackSlot {
  AcceleratorLvglCallbacks callbacks;
};

void StyleSurface(lv_obj_t* obj, uint32_t bg, int radius, int border_w = 0,
                  uint32_t border_c = kBorder) {
  lv_obj_set_style_bg_color(obj, lv_color_hex(bg), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(obj, radius, LV_PART_MAIN);
  lv_obj_set_style_border_width(obj, border_w, LV_PART_MAIN);
  if (border_w > 0) {
    lv_obj_set_style_border_color(obj, lv_color_hex(border_c), LV_PART_MAIN);
  }
  lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
}

void SetVisible(lv_obj_t* obj, bool visible) {
  if (!obj) return;
  const bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
  if (visible && hidden) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  if (!visible && !hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void SetEnabled(lv_obj_t* obj, bool enabled) {
  if (!obj) return;
  const bool disabled = lv_obj_has_state(obj, LV_STATE_DISABLED);
  if (enabled && disabled) lv_obj_remove_state(obj, LV_STATE_DISABLED);
  if (!enabled && !disabled) lv_obj_add_state(obj, LV_STATE_DISABLED);
}

void SetText(lv_obj_t* label, const char* text) {
  if (!label || !text) return;
  if (std::strcmp(lv_label_get_text(label), text) != 0) {
    lv_label_set_text(label, text);
  }
}

void SetBgColor(lv_obj_t* obj, uint32_t hex) {
  if (!obj) return;
  const auto c = lv_color_hex(hex);
  if (!lv_color_eq(lv_obj_get_style_bg_color(obj, LV_PART_MAIN), c)) {
    lv_obj_set_style_bg_color(obj, c, LV_PART_MAIN);
  }
}

lv_obj_t* MakeLabel(lv_obj_t* parent, const char* text, int x, int y,
                    uint32_t color, TextStylerFn styler, int scale = 256,
                    int width = 0) {
  auto* lbl = lv_label_create(parent);
  lv_label_set_text(lbl, text);
  lv_obj_set_pos(lbl, x, y);
  lv_obj_set_style_text_color(lbl, lv_color_hex(color), LV_PART_MAIN);
  // Center scaling a fixed-width label shifts the first glyph beyond its parent.
  // Use native font sizes for wrapped text so layout and visible edges agree.
  if (styler) styler(lbl, width > 0 && scale != 384 ? 256 : scale);
  if (width > 0) {
    lv_obj_set_width(lbl, width);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
  }
  return lbl;
}

struct ActionBinding {
  CallbackSlot* slot;
  AcceleratorUiAction action;
  AcceleratorLvglWidgets* question_view = nullptr;
};

lv_obj_t* MakeBtn(lv_obj_t* parent, const char* text, int x, int y, int w,
                  int h, uint32_t bg, uint32_t fg, CallbackSlot* slot,
                  AcceleratorUiAction action, TextStylerFn styler,
                  int scale = 256, lv_obj_t** out_label = nullptr) {
  auto* btn = lv_button_create(parent);
  StyleSurface(btn, bg, 16);
  lv_obj_set_pos(btn, x, y);
  lv_obj_set_size(btn, w, h);
  lv_obj_set_style_bg_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
  lv_obj_set_style_opa(btn, LV_OPA_50, LV_STATE_DISABLED);

  auto* lbl = lv_label_create(btn);
  lv_label_set_text(lbl, text);
  lv_obj_set_style_text_color(lbl, lv_color_hex(fg), LV_PART_MAIN);
  if (styler) styler(lbl, scale);
  lv_obj_center(lbl);
  if (out_label) *out_label = lbl;

  auto* binding = new ActionBinding{slot, action};
  lv_obj_add_event_cb(
      btn,
      [](lv_event_t* e) {
        const auto* b = static_cast<ActionBinding*>(lv_event_get_user_data(e));
        if (b && b->slot && b->slot->callbacks.on_action) {
          b->slot->callbacks.on_action(b->action);
        }
      },
      LV_EVENT_CLICKED, binding);
  lv_obj_add_event_cb(
      btn,
      [](lv_event_t* e) {
        delete static_cast<ActionBinding*>(lv_event_get_user_data(e));
      },
      LV_EVENT_DELETE, binding);
  return btn;
}

std::string CurrentSubjectDisplay(const AcceleratorSession& session) {
  const auto& filter = session.subjectFilter();
  if (filter.empty()) return "全部学科";
  for (const auto& s : session.subjects()) {
    if (s.id == filter) return s.name;
  }
  if (filter == "math") return "数学";
  if (filter == "chinese") return "语文";
  if (filter == "english") return "英语";
  if (filter == "physics") return "物理";
  if (filter == "chemistry") return "化学";
  if (filter == "history") return "历史";
  if (filter == "morality") return "道法";
  if (filter == "geography") return "地理";
  if (filter == "biology") return "生物";
  return filter;
}

}  // namespace

std::string StepSubjectFilter(const AcceleratorSession& session,
                              int direction) {
  const auto& list = session.subjects();
  if (list.empty()) return "";
  const auto& cur = session.subjectFilter();
  int idx = -1;  // -1 represents "" (all subjects)
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (list[i].id == cur) {
      idx = static_cast<int>(i);
      break;
    }
  }
  const int total = static_cast<int>(list.size()) + 1;  // slot 0 = "", 1..N = list
  int slot = idx + 1;
  slot = (slot + direction % total + total) % total;
  return slot == 0 ? std::string{} : list[static_cast<std::size_t>(slot - 1)].id;
}

void BuildAcceleratorLvglView(lv_obj_t* parent, AcceleratorLvglWidgets& w,
                              AcceleratorLvglCallbacks callbacks,
                              TextStylerFn style_text) {
  auto* slot = new CallbackSlot{std::move(callbacks)};

  // Fit cleanly within 720x720 with safe margin (684 x 668 centered -> 18px X, 26px Y).
  w.root = lv_obj_create(parent);
  StyleSurface(w.root, kPaper, 38);
  lv_obj_set_size(w.root, 720, 720);
  lv_obj_set_style_pad_hor(w.root, 18, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(w.root, 26, LV_PART_MAIN);
  lv_obj_center(w.root);
  lv_obj_remove_flag(w.root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(
      w.root,
      [](lv_event_t* e) {
        delete static_cast<CallbackSlot*>(lv_event_get_user_data(e));
      },
      LV_EVENT_DELETE, slot);

  // --- Header (y: 14..70, height 56) ---
  w.nav_btn = MakeBtn(w.root, "返回上页", 18, 8, 160, 62, kTealDark, kWhite, slot,
                      AcceleratorUiAction::BackToHome, style_text, 256,
                      &w.nav_label);
  w.title_label = MakeLabel(w.root, "学习加速器", 22, 24, kInk, style_text, 284,
                            260);
  lv_obj_set_height(w.title_label, 30);
  lv_label_set_long_mode(w.title_label, LV_LABEL_LONG_DOT);

  w.coins_badge = lv_obj_create(w.root);
  StyleSurface(w.coins_badge, kAmber, 16);
  lv_obj_set_pos(w.coins_badge, 278, 10);
  lv_obj_set_size(w.coins_badge, 212, 58);
  lv_obj_remove_flag(w.coins_badge, LV_OBJ_FLAG_SCROLLABLE);
  w.coins_label =
      MakeLabel(w.coins_badge, "0 币", 0, 0, kInk, style_text, 256);
  lv_obj_center(w.coins_label);
  lv_obj_set_x(w.coins_label, 15);
  study_art::add(w.coins_badge, study_art::Icon::Coin, 12, 15, 28);

  w.reconnect = MakeBtn(w.root, "离线 · 联网核对", 208, 8, 274, 62, kAmber, kInk,
                        slot, AcceleratorUiAction::Refresh, style_text);
  SetVisible(w.reconnect, false);
  w.close_btn = MakeBtn(w.root, "设备首页", 506, 8, 160, 62, kLilac, kInk, slot,
                        AcceleratorUiAction::CloseLearningPanel, style_text,
                        256);

  // --- Shared status / error / loading / empty state box (y: 136..580) ---
  w.status_box = lv_obj_create(w.root);
  StyleSurface(w.status_box, kWhite, 22, 2, kBorder);
  lv_obj_set_pos(w.status_box, 24, 144);
  lv_obj_set_size(w.status_box, 636, 420);
  lv_obj_remove_flag(w.status_box, LV_OBJ_FLAG_SCROLLABLE);
  w.status_title = MakeLabel(w.status_box, "正在同步学习进度...", 32, 92, kInk,
                             style_text, 296, 572);
  lv_obj_set_style_text_align(w.status_title, LV_TEXT_ALIGN_CENTER,
                              LV_PART_MAIN);
  w.status_detail = MakeLabel(w.status_box, "", 36, 162, kMuted, style_text,
                              256, 564);
  lv_obj_set_style_text_align(w.status_detail, LV_TEXT_ALIGN_CENTER,
                              LV_PART_MAIN);
  w.status_action_btn = MakeBtn(
      w.status_box, "刷新进度", 198, 286, 240, 62, kTeal, 0xFFFFFF, slot,
      AcceleratorUiAction::Refresh, style_text, 276, &w.status_action_label);

  w.picker = lv_obj_create(w.root);
  StyleSurface(w.picker, kWhite, 22, 2, kBorder);
  lv_obj_set_pos(w.picker, 24, 90);
  lv_obj_set_size(w.picker, 636, 540);
  lv_obj_remove_flag(w.picker, LV_OBJ_FLAG_SCROLLABLE);
  MakeLabel(w.picker, "选择学生", 32, 24, kInk, style_text, 296, 540);
  for (int i = 0; i < 3; ++i) {
    w.student_rows[i] = MakeBtn(w.picker, "", 28, 92 + i * 110, 576, 92,
        kMint, kInk, slot, static_cast<AcceleratorUiAction>(
            static_cast<int>(AcceleratorUiAction::Student0) + i),
        style_text, 256, &w.student_names[i]);
    lv_obj_set_width(w.student_names[i], 540);
    lv_label_set_long_mode(w.student_names[i], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(w.student_names[i], 40);
    lv_obj_set_style_text_align(w.student_names[i], LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  }
  w.more_students = MakeBtn(w.picker, "下一页", 196, 438, 240, 72, kTeal,
      kWhite, slot, AcceleratorUiAction::MoreStudents, style_text);
  SetVisible(w.picker, false);

  // --- 1) Today Overview View (y: 80..650) ---
  w.today_view = lv_obj_create(w.root);
  StyleSurface(w.today_view, kPaper, 0);
  lv_obj_set_pos(w.today_view, 18, 78);
  lv_obj_set_size(w.today_view, 648, 574);
  lv_obj_remove_flag(w.today_view, LV_OBJ_FLAG_SCROLLABLE);

  w.month = lv_obj_create(w.root);
  StyleSurface(w.month, kWhite, 26);
  lv_obj_set_pos(w.month, 18, 78);
  lv_obj_set_size(w.month, 648, 566);
  lv_obj_remove_flag(w.month, LV_OBJ_FLAG_SCROLLABLE);
  w.month_title = MakeLabel(w.month, "", 24, 18, kTealDark, style_text, 384, 370);
  w.month_count = MakeLabel(w.month, "", 376, 27, kTealDark, style_text, 256, 248);
  lv_obj_set_style_text_align(w.month_count, LV_TEXT_ALIGN_RIGHT, 0);
  const char* weekdays[] = {"一","二","三","四","五","六","日"};
  for (int i = 0; i < 7; ++i) {
    auto* day = MakeLabel(w.month, weekdays[i], 20 + i*88, 78,
                          i < 5 ? kMuted : study_art::sienna, style_text, 256, 80);
    lv_obj_set_style_text_align(day, LV_TEXT_ALIGN_CENTER, 0);
  }
  for (int i = 0; i < 31; ++i) {
    auto* cell = MakeLabel(w.month, std::to_string(i+1).c_str(), 0, 0, kInk, style_text, 384, 80);
    w.month_days[i] = cell;
    StyleSurface(cell, kPaper, 16);
    lv_obj_set_height(cell, 56);
    lv_obj_set_style_text_align(cell, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(cell, 5, 0);
    lv_obj_set_style_border_color(cell, lv_color_hex(0xEB942C), 0);
  }
  MakeLabel(w.month, "绿色为已打卡    橙色框为今天", 28, 509, kMuted, style_text, 256, 570);
  SetVisible(w.month, false);

  w.hero_card = MakeBtn(w.today_view, "", 0, 4, 648, 210, kTeal, kWhite,
                         slot, AcceleratorUiAction::OpenMonth, style_text);
  StyleSurface(w.hero_card, kTeal, 24);
  lv_obj_set_pos(w.hero_card, 0, 4);
  lv_obj_set_size(w.hero_card, 648, 210);
  lv_obj_remove_flag(w.hero_card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_grad_color(w.hero_card, lv_color_hex(0x118777), LV_PART_MAIN);
  lv_obj_set_style_bg_grad_dir(w.hero_card, LV_GRAD_DIR_HOR, LV_PART_MAIN);
  study_art::add(w.hero_card, study_art::Icon::Reader, 389, 10, 244);
  w.hero_date = MakeLabel(w.hero_card, "2026 / 12 / 26", 24, 16, 0xE6F7EF,
                          style_text, 256, 360);
  w.hero_heading = MakeLabel(w.hero_card, "今日学习", 24, 58, 0xFFFFFF,
                             style_text, 384, 260);
  w.hero_sub = MakeLabel(w.hero_card, "已完成 0 / 5 项任务", 24, 121, 0xE6F7EF,
                         style_text, 256, 360);
  const char* demo_names[] = {"小七", "小八", "学习少年"};
  for (int i = 0; i < 3; ++i) {
    w.demo_buttons[i] = MakeBtn(w.hero_card, demo_names[i], 18 + 122 * i, 144,
        115, 56, kWhite, kInk, slot,
        static_cast<AcceleratorUiAction>(static_cast<int>(AcceleratorUiAction::DemoSeven) + i),
        style_text, 256);
    SetVisible(w.demo_buttons[i], false);
  }
  w.switch_student = MakeBtn(w.root, "选择学生", 12, 8, 260, 62,
      kMint, kTealDark, slot, AcceleratorUiAction::ChooseStudent, style_text, 256, &w.switch_label);
  lv_obj_set_width(w.switch_label, 216);
  lv_obj_set_height(w.switch_label, 30);
  lv_label_set_long_mode(w.switch_label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_align(w.switch_label, LV_ALIGN_LEFT_MID, 12, 0);
  study_art::add(w.switch_student, study_art::Icon::Arrow, 231, 20, 21);
  SetVisible(w.switch_student, false);
  w.hero_bar = lv_bar_create(w.hero_card);
  lv_obj_set_pos(w.hero_bar, 24, 168);
  lv_obj_set_size(w.hero_bar, 315, 10);
  lv_bar_set_range(w.hero_bar, 0, 100);
  lv_obj_set_style_bg_color(w.hero_bar, lv_color_hex(0x54A79E), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(w.hero_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(w.hero_bar, lv_color_hex(0xFFCF6E),
                            LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(w.hero_bar, LV_OPA_COVER, LV_PART_INDICATOR);

  using study_art::Icon;
  w.cards_tile =
      MakeBtn(w.today_view, "", 0, 232, 314, 212, kWhite, kInk, slot,
              AcceleratorUiAction::OpenCards, style_text, 256);
  SetBgColor(w.cards_tile, 0xE7E7FD);
  lv_obj_set_style_radius(w.cards_tile, 28, LV_PART_MAIN);
  study_art::add(w.cards_tile, Icon::Cards, 22, 18, 42);
  study_art::add(w.cards_tile, Icon::Arrow, 264, 23, 24);
  MakeLabel(w.cards_tile, "记忆闪卡", 22, 67, study_art::violet, style_text, 384, 266);
  w.cards_tile_count = MakeLabel(w.cards_tile, "", 22, 117, study_art::violet, style_text, 384, 266);
  w.cards_tile_bar = lv_bar_create(w.cards_tile);
  lv_obj_set_pos(w.cards_tile_bar, 22, 177);
  lv_obj_set_size(w.cards_tile_bar, 266, 12);
  lv_bar_set_range(w.cards_tile_bar, 0, 100);
  lv_obj_set_style_bg_color(w.cards_tile_bar, lv_color_hex(0xCECEE9),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_color(w.cards_tile_bar, lv_color_hex(0x8282D5),
                            LV_PART_INDICATOR);

  w.questions_tile =
      MakeBtn(w.today_view, "", 334, 232, 314, 212, kWhite, kInk, slot,
              AcceleratorUiAction::OpenQuestions, style_text, 256);
  SetBgColor(w.questions_tile, 0xFFEBCE);
  lv_obj_set_style_radius(w.questions_tile, 28, LV_PART_MAIN);
  study_art::add(w.questions_tile, Icon::Pen, 22, 18, 42);
  study_art::add(w.questions_tile, Icon::Arrow, 264, 23, 24);
  MakeLabel(w.questions_tile, "启发刷题", 22, 67, study_art::sienna, style_text, 384, 266);
  w.questions_tile_count = MakeLabel(w.questions_tile, "", 22, 117, study_art::sienna, style_text, 384, 266);
  w.questions_tile_bar = lv_bar_create(w.questions_tile);
  lv_obj_set_pos(w.questions_tile_bar, 22, 177);
  lv_obj_set_size(w.questions_tile_bar, 266, 12);
  lv_bar_set_range(w.questions_tile_bar, 0, 100);
  lv_obj_set_style_bg_color(w.questions_tile_bar, lv_color_hex(0xEED9BC),
                            LV_PART_MAIN);
  lv_obj_set_style_bg_color(w.questions_tile_bar, lv_color_hex(0xE88D3D),
                            LV_PART_INDICATOR);

#ifdef CONFIG_CAMERA_OV2710
  w.checkin_banner = MakeBtn(w.today_view, "每日打卡", 0, 462, 204, 96, kMint, kInk, slot,
      AcceleratorUiAction::OpenCheckin, style_text, 320);
  w.review_entry = MakeBtn(w.today_view, "错题复习", 222, 462, 204, 96, 0xE6E7FC, kInk, slot,
      AcceleratorUiAction::OpenReview, style_text, 320);
  w.photo_entry = MakeBtn(w.today_view, "拍照录题", 444, 462, 204, 96, 0xFFDFAC, kInk, slot,
      AcceleratorUiAction::OpenPhoto, style_text, 320);
#else
  w.checkin_banner = MakeBtn(w.today_view, "", 0, 462, 314, 96, kWhite, kInk, slot,
      AcceleratorUiAction::OpenCheckin, style_text);
  study_art::add(w.checkin_banner, Icon::Date, 18, 29, 38);
  MakeLabel(w.checkin_banner, "每日打卡", 65, 25, kInk, style_text, 384, 134);
  w.checkin_streak_label = MakeLabel(w.checkin_banner, "", 195, 33, kTealDark, style_text, 256, 105);
  lv_obj_set_style_text_align(w.checkin_streak_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  w.review_entry = MakeBtn(w.today_view, "", 334, 462, 314, 96, kMint, kInk, slot,
      AcceleratorUiAction::OpenReview, style_text);
  study_art::add(w.review_entry, Icon::Book, 38, 28, 40);
  MakeLabel(w.review_entry, "错题复习", 94, 25, kTealDark, style_text, 384, 145);
  study_art::add(w.review_entry, Icon::Arrow, 253, 35, 24);
#endif
  // --- Shared Subject Filter Bar for Cards & Questions (y: 78..130) ---
  w.lesson_bar = lv_obj_create(w.root);
  StyleSurface(w.lesson_bar, kPaper, 0);
  lv_obj_set_pos(w.lesson_bar, 18, 76);
  lv_obj_set_size(w.lesson_bar, 648, 52);
  lv_obj_remove_flag(w.lesson_bar, LV_OBJ_FLAG_SCROLLABLE);

  w.subj_all_btn = MakeBtn(w.lesson_bar, "全部", 0, 2, 78, 46, kMint, kInk,
                           slot, AcceleratorUiAction::SubjectAll, style_text,
                           250);
  w.subj_prev_btn = MakeBtn(w.lesson_bar, "<", 86, 2, 52, 46, kWhite, kInk,
                            slot, AcceleratorUiAction::SubjectPrev, style_text,
                            264);
  w.subj_label = MakeLabel(w.lesson_bar, "全部学科", 144, 11, kInk, style_text,
                           264, 196);
  lv_obj_set_style_text_align(w.subj_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  w.subj_next_btn = MakeBtn(w.lesson_bar, ">", 346, 2, 52, 46, kWhite, kInk,
                            slot, AcceleratorUiAction::SubjectNext, style_text,
                            264);
  w.lesson_progress_label = MakeLabel(w.lesson_bar, "今日 0 / 15", 408, 11,
                                      kMuted, style_text, 256, 238);
  lv_obj_set_style_text_align(w.lesson_progress_label, LV_TEXT_ALIGN_RIGHT,
                              LV_PART_MAIN);

  // --- 2) Flashcards View (y: 134..654) ---
  w.cards_view = lv_obj_create(w.root);
  StyleSurface(w.cards_view, kPaper, 0);
  lv_obj_set_pos(w.cards_view, 18, 134);
  lv_obj_set_size(w.cards_view, 648, 520);
  lv_obj_remove_flag(w.cards_view, LV_OBJ_FLAG_SCROLLABLE);

  w.card_paper = lv_obj_create(w.cards_view);
  StyleSurface(w.card_paper, 0xF1F1FF, 28, 2, 0xD9D9F7);
  lv_obj_set_pos(w.card_paper, 0, 0);
  lv_obj_set_size(w.card_paper, 648, 422);
  lv_obj_set_style_pad_all(w.card_paper, 24, LV_PART_MAIN);
  lv_obj_set_flex_flow(w.card_paper, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(w.card_paper, 14, LV_PART_MAIN);
  lv_obj_set_scroll_dir(w.card_paper, LV_DIR_VER);

  w.card_meta = MakeLabel(w.card_paper, "", 0, 0, kTeal, style_text, 256, 590);
  w.card_front = MakeLabel(w.card_paper, "", 0, 0, kInk, style_text, 384, 590);
  w.card_divider = lv_obj_create(w.card_paper);
  StyleSurface(w.card_divider, kBorder, 0);
  lv_obj_set_size(w.card_divider, 590, 2);
  w.card_back =
      MakeLabel(w.card_paper, "", 0, 0, kTealDark, style_text, 384, 590);

  w.flip_btn = MakeBtn(w.cards_view, "翻看答案", 0, 438, 648, 74, study_art::violet,
                       0xFFFFFF, slot, AcceleratorUiAction::FlipCard,
                       style_text, 296, &w.flip_label);
  w.review_next = MakeBtn(w.cards_view, "下一道错题", 0, 438, 648, 74, kTealDark,
                          kWhite, slot, AcceleratorUiAction::NextReview, style_text, 296);

  w.rate_row = lv_obj_create(w.cards_view);
  StyleSurface(w.rate_row, kPaper, 0);
  lv_obj_set_pos(w.rate_row, 0, 434);
  lv_obj_set_size(w.rate_row, 648, 82);
  lv_obj_remove_flag(w.rate_row, LV_OBJ_FLAG_SCROLLABLE);

  const uint32_t rate_colors[4] = {kRose, kAmber, kMint, kLilac};
  const AcceleratorUiAction rate_actions[4] = {
      AcceleratorUiAction::RateAgain,
      AcceleratorUiAction::RateHard,
      AcceleratorUiAction::RateGood,
      AcceleratorUiAction::RateEasy,
  };
  const char* rate_init[4] = {"忘记了", "困难", "记住了", "太简单"};
  for (int i = 0; i < 4; ++i) {
    w.rate_btns[i] = MakeBtn(w.rate_row, rate_init[i], i * 165, 2, 153, 76,
                             rate_colors[i], kInk, slot, rate_actions[i],
                             style_text, 248, &w.rate_labels[i]);
    lv_obj_set_style_text_align(w.rate_labels[i], LV_TEXT_ALIGN_CENTER,
                                LV_PART_MAIN);
  }

  // --- 3) Multiple-Choice Questions View (y: 134..654) ---
  w.questions_view = lv_obj_create(w.root);
  StyleSurface(w.questions_view, kPaper, 0);
  lv_obj_set_pos(w.questions_view, 18, 134);
  lv_obj_set_size(w.questions_view, 648, 520);
  lv_obj_remove_flag(w.questions_view, LV_OBJ_FLAG_SCROLLABLE);

  // Scrollable content area above persistent submit button so long text never
  // pushes the action button off-screen.
  w.q_scroll = lv_obj_create(w.questions_view);
  StyleSurface(w.q_scroll, 0xFFF7EC, 28, 2, 0xF5DFC1);
  lv_obj_set_pos(w.q_scroll, 0, 0);
  lv_obj_set_size(w.q_scroll, 648, 426);
  lv_obj_set_style_pad_all(w.q_scroll, 16, LV_PART_MAIN);
  lv_obj_set_style_pad_ver(w.q_scroll, 12, LV_PART_MAIN);
  lv_obj_set_flex_flow(w.q_scroll, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_column(w.q_scroll, 12, LV_PART_MAIN);
  lv_obj_set_style_pad_row(w.q_scroll, 8, LV_PART_MAIN);
  lv_obj_set_scroll_dir(w.q_scroll, LV_DIR_VER);

  w.q_meta = MakeLabel(w.q_scroll, "", 0, 0, study_art::sienna, style_text, 256, 596);
  w.q_stem = MakeLabel(w.q_scroll, "", 0, 0, kInk, style_text, 384, 596);

  w.q_explain_box = lv_obj_create(w.q_scroll);
  StyleSurface(w.q_explain_box, kMintSoft, 14, 1, kBorder);
  lv_obj_set_width(w.q_explain_box, 596);
  lv_obj_set_height(w.q_explain_box, LV_SIZE_CONTENT);
  lv_obj_set_style_pad_all(w.q_explain_box, 8, LV_PART_MAIN);
  lv_obj_set_flex_flow(w.q_explain_box, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(w.q_explain_box, 6, LV_PART_MAIN);
  w.q_explain_title =
      MakeLabel(w.q_explain_box, "", 0, 0, kTealDark, style_text, 264, 564);
  w.q_explain_body =
      MakeLabel(w.q_explain_box, "", 0, 0, kInk, style_text, 384, 578);

  const AcceleratorUiAction opt_actions[4] = {
      AcceleratorUiAction::Option0,
      AcceleratorUiAction::Option1,
      AcceleratorUiAction::Option2,
      AcceleratorUiAction::Option3,
  };
  for (int i = 0; i < 4; ++i) {
    auto* btn = lv_button_create(w.q_scroll);
    StyleSurface(btn, kPaper, 14, 2, kBorder);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFC675), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(study_art::sienna), LV_STATE_PRESSED);
    lv_obj_set_width(btn, 596);
    lv_obj_set_height(btn, LV_SIZE_CONTENT);
    lv_obj_set_style_min_height(btn, 56, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, 12, LV_PART_MAIN);

    auto* lbl = MakeLabel(btn, "", 0, 0, kInk, style_text, 384, 558);
    lv_obj_set_align(lbl, LV_ALIGN_LEFT_MID);
    w.q_opt_btns[i] = btn;
    w.q_opt_labels[i] = lbl;

    auto* binding = new ActionBinding{slot, opt_actions[i], &w};
    lv_obj_add_event_cb(
        btn,
        [](lv_event_t* e) {
          const auto* b =
              static_cast<ActionBinding*>(lv_event_get_user_data(e));
          if (b && b->slot && b->slot->callbacks.on_action) {
            // Click delivery already owns the LVGL lock. Paint before queuing
            // the model action, without a second lock or a full page redraw.
            auto* target = static_cast<lv_obj_t*>(lv_event_get_target(e));
            if (lv_obj_has_state(target, LV_STATE_DISABLED)) return;
            PaintQuestionChoice(*b->question_view,
                static_cast<int>(b->action) - static_cast<int>(AcceleratorUiAction::Option0));
            b->slot->callbacks.on_action(b->action);
          }
        },
        LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(
        btn,
        [](lv_event_t* e) {
          delete static_cast<ActionBinding*>(lv_event_get_user_data(e));
        },
        LV_EVENT_DELETE, binding);
  }

  w.q_submit_btn = MakeBtn(
      w.questions_view, "提交答案", 0, 440, 648, 72, kTeal, 0xFFFFFF, slot,
      AcceleratorUiAction::SubmitOrNextQuestion, style_text, 290,
      &w.q_submit_label);

  // --- 4) Daily Check-in View (y: 80..654) ---
  w.checkin_view = lv_obj_create(w.root);
  StyleSurface(w.checkin_view, kPaper, 0);
  lv_obj_set_pos(w.checkin_view, 18, 80);
  lv_obj_set_size(w.checkin_view, 648, 574);
  lv_obj_remove_flag(w.checkin_view, LV_OBJ_FLAG_SCROLLABLE);

  w.chk_header_title =
      MakeLabel(w.checkin_view, "今日打卡任务", 8, 0, kInk, style_text, 384, 360);
  w.chk_earned_label = MakeLabel(w.checkin_view, "今日 +0 金币", 390, 8, kTeal,
                                 style_text, 272, 250);
  lv_obj_set_style_text_align(w.chk_earned_label, LV_TEXT_ALIGN_RIGHT,
                              LV_PART_MAIN);

  const AcceleratorUiAction core_actions[2] = {
      AcceleratorUiAction::OpenCards,
      AcceleratorUiAction::OpenQuestions,
  };
  const char* core_names[2] = {"记忆闪卡", "启发刷题"};
  for (int i = 0; i < 2; ++i) {
    w.chk_core_rows[i] =
        MakeBtn(w.checkin_view, "", 0, 52 + i * 78, 648, 68, kWhite, kInk, slot,
                core_actions[i], style_text, 256);
    SetBgColor(w.chk_core_rows[i], i ? 0xFFEBCE : kLilac);
    study_art::add(w.chk_core_rows[i], i ? Icon::Pen : Icon::Cards, 18, 16, 36);
    lv_obj_set_style_border_color(w.chk_core_rows[i], lv_color_hex(kBorder),
                                  LV_PART_MAIN);
    w.chk_core_labels[i] = MakeLabel(w.chk_core_rows[i], core_names[i], 70, 12,
                                     i ? study_art::sienna : study_art::violet, style_text, 384, 310);
    w.chk_core_counts[i] = MakeLabel(w.chk_core_rows[i], "0 / 15  >", 410, 18,
                                     kTeal, style_text, 264, 214);
    lv_obj_set_style_text_align(w.chk_core_counts[i], LV_TEXT_ALIGN_RIGHT,
                                LV_PART_MAIN);
  }

  const AcceleratorUiAction off_actions[4] = {
      AcceleratorUiAction::PromptOffline0,
      AcceleratorUiAction::PromptOffline1,
      AcceleratorUiAction::PromptOffline2,
      AcceleratorUiAction::PromptOffline3,
  };
  for (int i = 0; i < 4; ++i) {
    w.chk_offline_rows[i] =
        MakeBtn(w.checkin_view, "", 0, 208 + i * 74, 648, 68, kWhite, kInk,
                slot, off_actions[i], style_text, 256);
    lv_obj_set_style_border_width(w.chk_offline_rows[i], 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(w.chk_offline_rows[i], lv_color_hex(kBorder),
                                  LV_PART_MAIN);
    // Status is essential text even when a second submission is disabled.
    lv_obj_set_style_opa(w.chk_offline_rows[i], LV_OPA_COVER, LV_STATE_DISABLED);
    lv_obj_set_style_recolor_opa(w.chk_offline_rows[i], LV_OPA_TRANSP, LV_STATE_DISABLED);
    study_art::add(w.chk_offline_rows[i], Icon::Date, 18, 17, 34);
    w.chk_offline_titles[i] = MakeLabel(w.chk_offline_rows[i], "", 68, 19, kInk,
                                        style_text, 256, 390);
    w.chk_offline_status[i] = MakeLabel(w.chk_offline_rows[i], "去打卡 >", 448,
                                        19, kTeal, style_text, 256, 176);
    lv_obj_set_style_text_align(w.chk_offline_status[i], LV_TEXT_ALIGN_RIGHT,
                                LV_PART_MAIN);
  }

  w.chk_hint_label =
      MakeLabel(w.checkin_view, "提交后请家长确认，周末试卷单独记录。",
                8, 514, kMuted, style_text, 240, 632);

  // Modal confirmation dialog inside Check-in view
  w.chk_dialog = lv_obj_create(w.checkin_view);
  StyleSurface(w.chk_dialog, kWhite, 24, 3, kTeal);
  lv_obj_set_pos(w.chk_dialog, 24, 96);
  lv_obj_set_size(w.chk_dialog, 600, 396);
  lv_obj_remove_flag(w.chk_dialog, LV_OBJ_FLAG_SCROLLABLE);

  w.chk_dialog_title = MakeLabel(w.chk_dialog, "提交线下打卡", 28, 26, kInk,
                                 style_text, 300, 544);
  w.chk_dialog_desc = MakeLabel(w.chk_dialog, "请确认已完成对应任务，提交给家长审核：",
                                28, 76, kMuted, style_text, 256, 544);
  w.chk_confirm_default_btn = MakeBtn(
      w.chk_dialog, "已完成 1 篇，提交审核", 36, 152, 528, 66, kTeal, 0xFFFFFF,
      slot, AcceleratorUiAction::ConfirmCheckinDefault, style_text, 276);
  w.chk_confirm_math_normal_btn = MakeBtn(
      w.chk_dialog, "已完成 3 道普通题，提交审核", 36, 140, 528, 62, kTeal,
      0xFFFFFF, slot, AcceleratorUiAction::ConfirmCheckinMathNormal, style_text,
      272);
  w.chk_confirm_math_hard_btn = MakeBtn(
      w.chk_dialog, "已完成 1 道难题，提交审核", 36, 214, 528, 62, kMint, kInk,
      slot, AcceleratorUiAction::ConfirmCheckinMathHard, style_text, 272);
  w.chk_cancel_btn = MakeBtn(w.chk_dialog, "取消", 36, 302, 528, 58, kLilac,
                             kInk, slot,
                             AcceleratorUiAction::CancelCheckinPrompt,
                             style_text, 268);
}

void PaintQuestionChoice(AcceleratorLvglWidgets& w, int selected) {
  // Selection changes neither the text nor the layout. Keep scroll position.
  for (int i = 0; i < 4; ++i) {
    auto* button = w.q_opt_btns[i];
    const auto border = lv_color_hex(i == selected ? study_art::sienna : kBorder);
    SetBgColor(button, i == selected ? 0xFFDFAB : kPaper);
    if (!lv_color_eq(lv_obj_get_style_border_color(button, LV_PART_MAIN), border))
      lv_obj_set_style_border_color(button, border, LV_PART_MAIN);
  }
  SetEnabled(w.q_submit_btn, true);
}

void RenderAcceleratorLvglView(AcceleratorLvglWidgets& w,
                               const AcceleratorSession& session,
                               bool show_focus_switch) {
  if (!w.root) return;

  const bool busy = session.busy();
  const auto mode = session.mode();
  const auto& sum = session.summary();

  // Header
  const bool can_go_back = mode != ScreenMode::Today || (session.choosingStudent() && sum);
  SetVisible(w.nav_btn, can_go_back);
  (void)show_focus_switch;
  SetVisible(w.title_label, !can_go_back);
  SetVisible(w.coins_badge, !session.offline());
  SetVisible(w.reconnect, session.offline());
  lv_obj_set_x(w.reconnect, can_go_back ? 208 : 278);
  lv_obj_set_width(w.reconnect, can_go_back ? 274 : 212);
  SetEnabled(w.reconnect, !busy);
  lv_obj_set_x(w.coins_badge, mode == ScreenMode::Today ? 278 : 236);
  SetEnabled(w.nav_btn, !session.alarmActive() && (!busy || session.activeRead()));
  if (sum.has_value()) {
    std::string learner_hdr =
        sum->name + " · " +
        FormatGradeSemesterLabel(sum->grade, sum->semester_key);
    SetText(w.title_label, learner_hdr.c_str());
    // Keep the grade visible even for a long UTF-8 nickname.
    size_t end = 0;
    for (int i = 0; i < 4 && end < sum->name.size(); ++i) {
      do { ++end; } while (end < sum->name.size() && (sum->name[end] & 0xc0) == 0x80);
    }
    const auto caption = sum->name.substr(0, end) +
        (end < sum->name.size() ? "... " : " · ") +
        FormatGradeSemesterLabel(sum->grade, sum->semester_key);
    SetText(w.switch_label, caption.c_str());
  } else {
    SetText(w.title_label, "学习加速器");
  }

  char coin_buf[32];
  std::snprintf(coin_buf, sizeof(coin_buf), "今日获得 %d 币",
                sum.has_value() ? sum->earned : 0);
  SetText(w.coins_label, coin_buf);

  // Avoid invalidating the whole lesson every half second.
  const bool lesson = sum && !session.choosingStudent() && session.errorKind()==ErrorKind::None &&
                      (mode==ScreenMode::Questions || mode==ScreenMode::Cards);
  SetVisible(w.status_box, false);
  SetVisible(w.month, false);
  SetVisible(w.today_view, false);
  if (!lesson) SetVisible(w.lesson_bar, false);
  if (!lesson || mode != ScreenMode::Cards || !session.currentCard()) SetVisible(w.cards_view, false);
  if (!lesson || mode != ScreenMode::Questions || !session.currentQuestion()) SetVisible(w.questions_view, false);
  SetVisible(w.checkin_view, false);

  SetVisible(w.switch_student, false);
  SetVisible(w.picker, session.choosingStudent());
  if (session.choosingStudent()) {
    const auto& profiles = session.students();
    SetVisible(w.more_students, profiles.size() > 3);
    for (int i = 0; i < 3; ++i) {
      const auto index = session.studentOffset() + i;
      SetVisible(w.student_rows[i], index < profiles.size());
      if (index >= profiles.size()) {
        SetText(w.student_names[i], "");
        continue;
      }
      const auto& profile = profiles[index];
      const auto title = std::to_string(index + 1) + "    " +
          FormatGradeSemesterLabel(profile.grade, "") + "    " + profile.name;
      SetText(w.student_names[i], title.c_str());
      SetBgColor(w.student_rows[i], sum && profile.id == sum->student ? kAmber : kMint);
    }
    return;
  }

  // 1. Error / unconfigured / initial loading state
  if (session.errorKind() != ErrorKind::None) {
    SetVisible(w.status_box, true);
    const char* err_heading = "服务提示";
    switch (session.errorKind()) {
      case ErrorKind::Unauthorized:
        err_heading = "设备未绑定或认证失效";
        break;
      case ErrorKind::Conflict:
        err_heading = "学习进度或日期已更新";
        break;
      case ErrorKind::Rejected:
        err_heading = "内容范围已变更或已提交";
        break;
      case ErrorKind::Network:
        err_heading = "网络连接中断";
        break;
      case ErrorKind::NetworkUncertain:
        err_heading = "结果待核对（请勿重复提交）";
        break;
      case ErrorKind::Server:
      case ErrorKind::Protocol:
      case ErrorKind::NotFound:
        err_heading = "学习服务暂不可用";
        break;
      case ErrorKind::None:
        break;
    }
    SetText(w.status_title, err_heading);
    SetText(w.status_detail, session.errorMessage().c_str());
    SetText(w.status_action_label,
            session.writeUncertain() ? "刷新核对进度" : "刷新进度");
    SetEnabled(w.status_action_btn, !busy);
    return;
  }

  if (!sum.has_value()) {
    SetVisible(w.status_box, true);
    SetText(w.status_title, "正在同步学习进度...");
    SetText(w.status_detail, "请稍候，正在从学习加速器读取今日任务与教材章节");
    SetText(w.status_action_label, "刷新");
    SetEnabled(w.status_action_btn, !busy);
    return;
  }

  if (mode == ScreenMode::Month) {
    SetVisible(w.month, true);
    const auto& date = sum->today;
    const auto& days = sum->month_days;
    SetText(w.month_title, (date.substr(0,4) + "年" + date.substr(5,2) + "月打卡").c_str());
    // Monday-first Gregorian weekday for the first day, independent of host TZ.
    const int month = std::atoi(date.c_str()+5);
    const int year = std::atoi(date.c_str());
    const int today = std::atoi(date.c_str()+8);
    const int y = year - (month < 3);
    const int offsets[] = {0,3,2,5,0,3,5,1,4,6,2,4};
    const int lengths[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    const bool leap = year%4==0 && (year%100!=0 || year%400==0);
    const int m = std::clamp(month,1,12)-1;
    const int first = (y+y/4-y/100+y/400+offsets[m]+7)%7;
    const bool valid = year>=2000 && month==m+1 &&
        int(days.size())==lengths[m]+(leap && m==1) && today>=1 && today<=int(days.size());
    SetText(w.month_count, valid ?
        ("已打卡 " + std::to_string(std::count(days.begin(),days.end(),'1')) + " 天").c_str() :
        "月记录暂不可用");
    for (int i=0;i<31;++i) {
      auto* cell=w.month_days[i];
      SetVisible(cell, valid && i<int(days.size()));
      if (!valid || i>=int(days.size())) continue;
      const int pos=first+i;
      lv_obj_set_pos(cell,20+88*(pos%7),118+62*(pos/7));
      SetBgColor(cell, days[i]=='1' ? kTeal : kPaper);
      lv_obj_set_style_text_color(cell,lv_color_hex(days[i]=='1' ? kWhite :
          i+1>today ? kMuted : kInk),0);
      lv_obj_set_style_border_width(cell, i+1==today ? 3 : 0,0);
    }
    return;
  }

  // 2. Today overview
  if (mode == ScreenMode::Today) {
    SetVisible(w.today_view, true);
    std::string date_disp = sum->today;
    for (std::size_t i = 0; i < date_disp.size(); ++i) {
      if (date_disp[i] == '-') date_disp[i] = '/';
    }

    SetVisible(w.switch_student, !session.students().empty());
    SetVisible(w.title_label, session.students().empty());
    SetEnabled(w.switch_student, !session.offline() && !busy && !session.writeUncertain());
    const bool demo = sum->demo_grade != 0;
    date_disp += demo ? "    ·    选择学生" : "    ·    本月打卡  >";
    lv_obj_set_y(w.hero_date, demo ? 8 : 20);
    lv_obj_set_y(w.hero_heading, demo ? 39 : 59);
    lv_obj_set_y(w.hero_sub, demo ? 84 : 113);
    lv_obj_set_y(w.hero_bar, demo ? 120 : 164);
    SetText(w.hero_date, date_disp.c_str());
    for (int i = 0; i < 3; ++i) {
      const bool selected = sum->demo_grade == 7 + i;
      SetVisible(w.demo_buttons[i], sum->demo_grade != 0);
      SetBgColor(w.demo_buttons[i], selected ? kAmber : kWhite);
      SetEnabled(w.demo_buttons[i], !busy && !session.writeUncertain());
    }
    SetText(w.hero_heading, sum->checked_today ? "今日已打卡" : "今日学习");

    char sub_buf[96];
    std::snprintf(sub_buf, sizeof(sub_buf),
                  "已完成 %d / %d 项  ·  余额 %d 币",
                  sum->completed_core_count, sum->task_count, sum->available_coins);
    SetText(w.hero_sub, sub_buf);

    const int hero_pct =
        sum->task_count > 0
            ? (sum->completed_core_count * 100) / sum->task_count
            : 0;
    lv_bar_set_value(w.hero_bar, hero_pct > 100 ? 100 : hero_pct, LV_ANIM_OFF);

    char cards_cnt[48];
    std::snprintf(cards_cnt, sizeof(cards_cnt), "%d / %d 张",
                  sum->counts.cards, sum->goals.cards);
    SetText(w.cards_tile_count, cards_cnt);
    const int c_pct = sum->goals.cards > 0
                          ? (sum->counts.cards * 100) / sum->goals.cards
                          : 0;
    lv_bar_set_value(w.cards_tile_bar, c_pct > 100 ? 100 : c_pct, LV_ANIM_OFF);

    char q_cnt[48];
    std::snprintf(q_cnt, sizeof(q_cnt), "%d / %d 题", sum->counts.questions,
                  sum->goals.questions);
    SetText(w.questions_tile_count, q_cnt);
    const int q_pct = sum->goals.questions > 0
                          ? (sum->counts.questions * 100) / sum->goals.questions
                          : 0;
    lv_bar_set_value(w.questions_tile_bar, q_pct > 100 ? 100 : q_pct,
                     LV_ANIM_OFF);

    char streak_buf[48];
    std::snprintf(streak_buf, sizeof(streak_buf), "连续%d天", sum->streak);
    if(w.checkin_streak_label) SetText(w.checkin_streak_label, streak_buf);
    if(w.photo_entry) SetEnabled(w.photo_entry,!busy && !session.writeUncertain() && !session.students().empty());

    SetEnabled(w.cards_tile, !busy);
    SetEnabled(w.questions_tile, !busy);
    SetEnabled(w.checkin_banner, !busy);
    SetEnabled(w.review_entry, !busy && !session.writeUncertain());
    return;
  }

  // 3. Daily Check-in view
  if (mode == ScreenMode::Checkin) {
    SetVisible(w.checkin_view, true);
    SetText(w.chk_header_title,
            sum->checked_today ? "今日已打卡完成" : "今日打卡任务");
    char earned_buf[48];
    std::snprintf(earned_buf, sizeof(earned_buf), "已完成 %d / %d 项", sum->completed_core_count, sum->task_count);
    SetText(w.chk_earned_label, earned_buf);

    char c0[64], c1[64];
    std::snprintf(c0, sizeof(c0), "%s %d / %d 张 >",
                  sum->counts.cards >= sum->goals.cards ? "[已达标]" : "",
                  sum->counts.cards, sum->goals.cards);
    std::snprintf(c1, sizeof(c1), "%s %d / %d 题 >",
                  sum->counts.questions >= sum->goals.questions ? "[已达标]" : "",
                  sum->counts.questions, sum->goals.questions);
    SetText(w.chk_core_counts[0], c0);
    SetText(w.chk_core_counts[1], c1);
    SetEnabled(w.chk_core_rows[0], !busy);
    SetEnabled(w.chk_core_rows[1], !busy);

    const bool show_offline = sum->task_count > 2;
    for (int i = 0; i < 4; ++i) {
      const bool exists =
          show_offline && static_cast<std::size_t>(i) < sum->offline.size();
      SetVisible(w.chk_offline_rows[i], exists);
      if (!exists) continue;
      const auto& spec = sum->offline[static_cast<std::size_t>(i)];
      std::string row_title = spec.label + " · " + spec.target;
      SetText(w.chk_offline_titles[i], row_title.c_str());

      OfflineStatus st = OfflineStatus::None;
      const auto it = sum->counts.offline.find(spec.id);
      if (it != sum->counts.offline.end()) st = it->second.status;

      const char* st_text = "去打卡 >";
      uint32_t bg = kWhite;
      bool clickable = !busy;
      if (st == OfflineStatus::Pending) {
        st_text = "待家长审核";
        bg = kAmber;
        clickable = false;
      } else if (st == OfflineStatus::Confirmed) {
        st_text = "已确认";
        bg = kMintSoft;
        clickable = false;
      } else if (st == OfflineStatus::Returned) {
        st_text = "退回·重提 >";
        bg = kRose;
      }
      SetText(w.chk_offline_status[i], st_text);
      SetBgColor(w.chk_offline_rows[i], bg);
      SetEnabled(w.chk_offline_rows[i], clickable);
    }
    SetVisible(w.chk_hint_label, show_offline);

    const auto& pending_task = session.pendingCheckinTaskId();
    SetVisible(w.chk_dialog, !pending_task.empty());
    if (!pending_task.empty()) {
      std::string dlg_title = "提交线下打卡";
      for (const auto& spec : sum->offline) {
        if (spec.id == pending_task) {
          dlg_title = spec.label + "（" + spec.target + "）";
          break;
        }
      }
      SetText(w.chk_dialog_title, dlg_title.c_str());
      const bool is_math = (pending_task == "math");
      SetVisible(w.chk_confirm_default_btn, !is_math);
      SetVisible(w.chk_confirm_math_normal_btn, is_math);
      SetVisible(w.chk_confirm_math_hard_btn, is_math);
      SetEnabled(w.chk_confirm_default_btn, !busy);
      SetEnabled(w.chk_confirm_math_normal_btn, !busy);
      SetEnabled(w.chk_confirm_math_hard_btn, !busy);
      SetEnabled(w.chk_cancel_btn, !busy);
    }
    return;
  }

  // 4. Cards or Questions lesson bar
  SetVisible(w.lesson_bar, true);
  SetText(w.subj_label, CurrentSubjectDisplay(session).c_str());
  SetBgColor(w.subj_all_btn, session.subjectFilter().empty() ? kMint : kWhite);
  const bool can_switch_subj = !busy && !session.answerResult().has_value();
  SetEnabled(w.subj_all_btn, can_switch_subj);
  SetEnabled(w.subj_prev_btn, can_switch_subj && !session.subjects().empty());
  SetEnabled(w.subj_next_btn, can_switch_subj && !session.subjects().empty());

  char prog_buf[64];
  if (mode == ScreenMode::Cards) {
    std::snprintf(prog_buf, sizeof(prog_buf), "今日 %d / %d 张",
                  sum->counts.cards, sum->goals.cards);
  } else {
    std::snprintf(prog_buf, sizeof(prog_buf), "今日 %d / %d 题",
                  sum->counts.questions, sum->goals.questions);
  }
  SetText(w.lesson_progress_label, prog_buf);

  if (mode == ScreenMode::Cards) {
    const bool review = session.reviewingMistakes();
    SetVisible(w.review_next, false);
    SetVisible(w.lesson_bar, !review);
    SetText(w.flip_label, review ? "查看答案与解析" : "翻看答案");
    const auto& card = session.currentCard();
    if (!card.has_value()) {
      SetVisible(w.status_box, true);
      if (review) {
        SetText(w.status_title, busy ? "正在读取错题" : "当前范围没有更多错题");
        SetText(w.status_detail, "只显示当前学生、当前教材范围内未掌握的错题。");
        SetText(w.status_action_label, "返回今日学习");
        return;
      }
      SetText(w.status_title,
              busy ? "正在获取记忆闪卡..." : "当前范围暂无可用闪卡");
      SetText(w.status_detail,
              busy ? "正在按绑定教材章节获取下一张闪卡"
                   : "可点击上方切换其他学科，或在家长督学端调整教学章节进度。");
      SetText(w.status_action_label, "返回今日学习");
      return;
    }
    SetVisible(w.cards_view, true);
    // Display grade, term, subject, edition, chapter, and topic strictly from server `course`.
    std::string meta = FormatGradeSemesterLabel(card->grade, card->course.term) +
                       " · " + card->subject + " · " + card->course.edition +
                       " · " + (card->review ? "到期复习" : "新卡") + "\n" +
                       card->course.unit + " · " + card->course.name;
    if (review) meta = "错题复习  " + card->tag + "  ·  " + card->subject + "  ·  " + card->course.unit;
    SetText(w.card_meta, meta.c_str());
    SetVisible(w.review_next, review && (session.cardFlipped() || card->formula_unsupported));
    SetEnabled(w.review_next, !busy);

    if (card->formula_unsupported) {
      SetText(w.card_front,
              "该闪卡包含当前屏幕暂不支持直接排版的复杂公式，请在网页端查看或切换其他学科。");
      SetVisible(w.card_divider, false);
      SetVisible(w.card_back, false);
      SetVisible(w.flip_btn, false);
      SetVisible(w.rate_row, false);
      return;
    }

    if (card->display_front != lv_label_get_text(w.card_front))
      lv_obj_scroll_to_y(w.card_paper, 0, LV_ANIM_OFF);
    SetText(w.card_front, card->display_front.c_str());
    const bool flipped = session.cardFlipped();
    SetVisible(w.card_divider, flipped);
    SetVisible(w.card_back, flipped);
    if (flipped) {
      SetText(w.card_back, card->display_back.c_str());
    }
    SetVisible(w.flip_btn, !flipped);
    SetEnabled(w.flip_btn, !busy);
    SetVisible(w.rate_row, flipped && !review);

    if (flipped && !review) {
      const std::string labels[4] = {
          "忘记了\n" + card->intervals.again,
          "困难\n" + card->intervals.hard,
          "记住了\n" + card->intervals.good,
          "太简单\n" + card->intervals.easy,
      };
      for (int i = 0; i < 4; ++i) {
        const bool draft = session.draftRating() == static_cast<CardRating>(i);
        const auto text = draft ? labels[i].substr(0, labels[i].find('\n')) +
            (session.offline() ? "\n未提交" : "\n点此确认") : labels[i];
        SetText(w.rate_labels[i], text.c_str());
        SetEnabled(w.rate_btns[i], !busy);
      }
    }
    return;
  }

  if (mode == ScreenMode::Questions) {
    const auto& q = session.currentQuestion();
    if (!q.has_value()) {
      SetVisible(w.status_box, true);
      SetText(w.status_title,
              busy ? "正在获取单选题..." : "当前范围暂无未答单选题");
      SetText(w.status_detail,
              busy ? "正在按绑定教材章节获取下一道单选题"
                   : "今日该范围题目已答完或暂无映射，可切换其他学科或刷新。");
      SetText(w.status_action_label, "返回今日学习");
      return;
    }
    SetVisible(w.questions_view, true);
    std::string meta = FormatGradeSemesterLabel(q->grade, q->course.term) +
                       " · " + q->subject + " · " + q->course.edition + "\n" +
                       q->course.unit + " · " + q->course.name;
    if (q->formula_unsupported) SetVisible(w.q_meta, true);
    SetText(w.q_meta, meta.c_str());

    if (q->formula_unsupported) {
      SetText(w.q_stem,
              "该题包含复杂数学公式排版，为避免公式显示残缺影响审题，请换一道题或在网页端作答。");
      SetVisible(w.q_explain_box, false);
      for (int i = 0; i < 4; ++i) SetVisible(w.q_opt_btns[i], false);
      SetText(w.q_submit_label, "换一道题");
      SetEnabled(w.q_submit_btn, !busy);
      return;
    }

    if (q->display_stem != lv_label_get_text(w.q_stem))
      lv_obj_scroll_to_y(w.q_scroll, 0, LV_ANIM_OFF);
    SetText(w.q_stem, q->display_stem.c_str());
    const auto& res = session.answerResult();
    SetVisible(w.q_explain_box, res.has_value());
    if (res.has_value()) {
      char ans_hdr[96];
      std::snprintf(ans_hdr, sizeof(ans_hdr), "%s · 正确答案 %c",
                    res->correct ? "回答正确！" : "已加入错题本",
                    static_cast<char>('A' + res->answer));
      SetText(w.q_explain_title, ans_hdr);
      SetText(w.q_explain_body, res->display_explanation.c_str());
      SetBgColor(w.q_explain_box, res->correct ? kMintSoft : kRose);
    }

    const auto chosen = session.selectedChoice();
    for (int i = 0; i < 4; ++i) {
      const bool has_opt =
          static_cast<std::size_t>(i) < q->display_options.size();
      SetVisible(w.q_opt_btns[i], has_opt);
      if (!has_opt) continue;
      std::string opt_txt = std::string(1, static_cast<char>('A' + i)) + ".  " +
                            q->display_options[static_cast<std::size_t>(i)];
      SetText(w.q_opt_labels[i], opt_txt.c_str());

      uint32_t opt_bg = kPaper;
      uint32_t border_c = kBorder;
      if (res.has_value()) {
        if (i == res->answer) {
          opt_bg = kMint;
          border_c = kTeal;
        } else if (chosen.has_value() && *chosen == i) {
          opt_bg = kRose;
          border_c = 0xC65B5B;
        }
      } else if (chosen.has_value() && *chosen == i) {
        opt_bg = 0xFFDFAB;
        border_c = study_art::sienna;
      }
      SetBgColor(w.q_opt_btns[i], opt_bg);
      lv_obj_set_style_border_color(w.q_opt_btns[i], lv_color_hex(border_c),
                                    LV_PART_MAIN);
      SetEnabled(w.q_opt_btns[i], !busy && !res.has_value());
    }

    // Compare the two layouts using actual glyph metrics, including forced breaks.
    const auto height = [](lv_obj_t* label, int width) {
      lv_point_t size{};
      lv_text_get_size(&size, lv_label_get_text(label),
                       lv_obj_get_style_text_font(label, LV_PART_MAIN),
                       lv_obj_get_style_text_letter_space(label, LV_PART_MAIN),
                       lv_obj_get_style_text_line_space(label, LV_PART_MAIN),
                       width, LV_TEXT_FLAG_NONE);
      return static_cast<int>(size.y);
    };
    const int count = static_cast<int>(q->display_options.size());
    int half[2]{}, full[4]{};
    int single = (count - 1) * 8;
    for (int i = 0; i < count; ++i) {
      half[i / 2] = std::max(half[i / 2], height(w.q_opt_labels[i], 270) + 18);
      full[i] = std::max(64, height(w.q_opt_labels[i], 568) + 18);
      single += full[i];
    }
    const int rows = (count + 1) / 2;
    const int stem = height(w.q_stem, 596);
    const int meta_height = height(w.q_meta, 596);
    // 426 px panel minus borders, vertical padding and the inter-row gaps.
    const int explanation = res ? 18 + 6 + 8 + height(w.q_explain_title, 564) +
        height(w.q_explain_body, 578) : 0;
    const int room = 398 - stem - 8 - explanation;
    const int preferred = (room - (res ? 0 : meta_height) - rows * 8) / rows;
    int grid = (rows - 1) * 8;
    for (int row = 0; row < rows; ++row) {
      half[row] = std::max(half[row], std::clamp(preferred, 70, 124));
      grid += half[row];
    }
    const bool columns = grid <= single || grid + meta_height + 8 <= room;
    const int needed = columns ? grid : single;
    SetVisible(w.q_meta, needed + meta_height + 8 <= room);
    for (int i = 0; i < count; ++i) {
      const bool wide = !columns || (i == count - 1 && count % 2);
      lv_obj_set_width(w.q_opt_labels[i], wide ? 568 : 270);
      lv_obj_set_size(w.q_opt_btns[i], wide ? 596 : 298,
                      columns ? half[i / 2] : full[i]);
    }

    SetText(w.q_submit_label, busy ? "正在提交..." : session.offline() ? "联网核对后再提交" :
            (res.has_value() ? "下一题  >" : "提交答案"));
    SetEnabled(w.q_submit_btn,
               !busy && (res.has_value() || chosen.has_value()));
  }
}

#ifdef CLAW4_FAMILY_SMOKE
bool FamilySmoke::eligible(const AcceleratorSession& s) const {
  const auto& roster = s.students();
  return roster.size() == 4 && roster[0].name == "联调九" && roster[0].grade == "grade9" &&
         roster[1].name == "联调七" && roster[1].grade == "grade7" &&
         roster[2].name == "联调八" && roster[2].grade == "grade8" &&
         roster[3].name == "联调同学" && roster[3].grade == "grade7";
}

void FamilySmoke::advance(AcceleratorLvglWidgets& w, const AcceleratorSession& s) {
  if (failed || done() || s.busy() || s.alarmActive()) return;
  if (!eligible(s) || s.offline() || !s.summary() || s.errorKind() != ErrorKind::None) {
    failed = true;
    return;
  }
  const auto& roster = s.students();
  const int expected = step < 2 ? 0 : step < 7 ? 1 : step < 12 ? 2 : 1;
  if (s.summary()->student != roster[expected].id || s.summary()->grade != roster[expected].grade) {
    failed = true;
    return;
  }
  lv_obj_t* button = nullptr;
  switch (step) {
    case 0: case 5: case 10: button = w.switch_student; break;
    case 1: case 6: button = w.student_rows[step == 1 ? 1 : 2]; break;
    case 2: button = w.cards_tile; break;
    case 3: if (s.currentCard()) button = w.flip_btn; break;
    case 4: if (s.cardFlipped()) button = w.nav_btn; break;
    case 7: button = w.questions_tile; break;
    case 8: if (s.currentQuestion()) button = w.q_opt_btns[0]; break;
    case 9: if (s.selectedChoice() == 0) button = w.nav_btn; break;
    case 11: button = w.student_rows[1]; break;
    case 12: button = w.close_btn; break;
  }
  if (!button || !lv_obj_is_visible(button) || lv_obj_has_state(button, LV_STATE_DISABLED)) {
    failed = true;
    return;
  }
  ++step;
  lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
}
#endif

}  // namespace claw4::v6
