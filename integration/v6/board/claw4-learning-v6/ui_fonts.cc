#include "ui_fonts.h"
#include "sdkconfig.h"

#ifdef CONFIG_CLAW4_TIMER_PREVIEW
#include "cbin_font.h"
#include <cstdint>
#include <material_symbols.h>

LV_FONT_DECLARE(font_material_symbols_30_4);
extern const uint8_t kChineseFont[] asm("_binary_font_noto_sans_common_20_4_bin_start");

const lv_font_t* Claw4UiTextFont() {
    static const auto* font = cbin_font_create(const_cast<uint8_t*>(kChineseFont));
    return font ? font : LV_FONT_DEFAULT;
}

void Claw4UiSetTextSize(lv_obj_t* label, int scale) {
    // Native glyph metrics keep wrapping and scroll extents aligned with ink.
    if (scale == 384) {
        extern const uint8_t reading[] asm("_binary_font_noto_sans_common_30_4_bin_start");
        static const auto* large = cbin_font_create(const_cast<uint8_t*>(reading));
        lv_obj_set_style_text_font(label, large ? large : Claw4UiTextFont(), LV_PART_MAIN);
        return;
    }
    lv_obj_set_style_text_font(label, Claw4UiTextFont(), LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_x(label, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(label, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_scale_x(label, scale, LV_PART_MAIN);
    lv_obj_set_style_transform_scale_y(label, scale, LV_PART_MAIN);
}

const lv_font_t* Claw4UiIconFont() { return &font_material_symbols_30_4; }

lv_obj_t* Claw4UiAddIcon(lv_obj_t* parent, const char* symbol, uint32_t color) {
    auto* icon = lv_label_create(parent);
    lv_obj_set_style_text_font(icon, Claw4UiIconFont(), LV_PART_MAIN);
    lv_obj_set_style_text_color(icon, lv_color_hex(color), LV_PART_MAIN);
    lv_label_set_text(icon, symbol);
    return icon;
}

lv_obj_t* Claw4UiShortcut(lv_obj_t* parent, int x, const char* title, const char* symbol,
                          uint32_t background, uint32_t badge, lv_obj_t** title_label) {
    auto* button = lv_button_create(parent);
    lv_obj_set_pos(button, x, 96);
    lv_obj_set_size(button, 324, 208);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(button, 32, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(background), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);

    auto* disc = lv_obj_create(button);
    lv_obj_remove_style_all(disc);
    lv_obj_remove_flag(disc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(disc, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(disc, 96, 96);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(disc, lv_color_hex(badge), LV_PART_MAIN);
    lv_obj_set_style_radius(disc, 34, LV_PART_MAIN);
    lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 24);
    auto* icon = Claw4UiAddIcon(disc, symbol, 0x183D4C);
    lv_obj_set_style_transform_pivot_x(icon, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(icon, lv_pct(50), LV_PART_MAIN);
    lv_obj_set_style_transform_scale(icon, 468, LV_PART_MAIN);
    lv_obj_center(icon);
    auto* label = lv_label_create(button);
    Claw4UiSetTextSize(label, 384);
    lv_obj_set_style_text_color(label, lv_color_hex(0x163648), LV_PART_MAIN);
    lv_label_set_text(label, title);
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -25);
    if (title_label) *title_label = label;
    return button;
}
#endif
