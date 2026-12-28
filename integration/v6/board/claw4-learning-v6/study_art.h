#pragma once

#include <lvgl.h>
#include <cstdint>
#include <initializer_list>

// Resolution-independent LVGL artwork. Each illustration is one non-interactive
// object; its parent keeps the entire tap area, including the pixels under it.
namespace study_art {
enum class Icon : uintptr_t { Reader = 1, Tomato, Voice, Settings, Cards, Pen, Date, Book, Arrow, Coin, Check };
constexpr uint32_t ink = 0x153949, snow = 0xFFFDF6, gold = 0xFFBE52, mint = 0x6BF2CE;
constexpr uint32_t violet = 0x494889, sienna = 0x91471A, teal = 0x086D61;

struct Brush {
    lv_layer_t* layer;
    int x, y, width, units;
    int s(int n) const { return (width * n + units / 2) / units; }
    void box(int a, int b, int w, int h, int radius, uint32_t color, int border = 0,
             uint32_t outline = ink) const {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(color);
        d.bg_opa = LV_OPA_COVER;
        d.radius = s(radius);
        d.border_width = s(border);
        d.border_color = lv_color_hex(outline);
        lv_area_t area{x + s(a), y + s(b), x + s(a+w)-1, y + s(b+h)-1};
        lv_draw_rect(layer, &d, &area);
    }
    void line(int a, int b, int c, int e, int weight, uint32_t color) const {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.p1.x = x + s(a); d.p1.y = y + s(b);
        d.p2.x = x + s(c); d.p2.y = y + s(e);
        d.width = s(weight);
        d.round_start = d.round_end = 1;
        d.color = lv_color_hex(color);
        lv_draw_line(layer, &d);
    }
    void spark(int a, int b, int r) const {
        line(a-r,b,a+r,b,5,gold); line(a,b-r,a,b+r,5,gold);
        box(a-5,b-5,11,11,5,0xFFE598);
    }
    void robot(bool reading, bool stop) const {
        spark(20,61,13); spark(235,98,10);
        box(202,19,10,10,5,gold);
        line(128,21,128,45,8,ink);
        box(114,2,28,28,14,gold,6);
        box(24,71,208,64,24,gold,6);
        box(40,33,176,131,51,snow,7);
        box(54,49,148,95,40,ink);
        if (stop) box(108,76,40,40,8,gold);
        else {
            for (int a : {88,158}) line(a,83,a,98,9,mint);
            line(114,105,123,112,7,mint); line(123,112,132,112,7,mint);
            line(132,112,141,105,7,mint);
        }
        if (reading) {
            for (int side : {-1,1}) {
                const int edge = 128 + side*94;
                line(edge,132,128,158,22,ink);
                line(edge,132,128,158,10,snow);
                box(side < 0 ? 28 : 124,141,104,69,12,gold,6);
                line(edge,142,128,161,8,ink);
                line(edge,150,128,169,7,gold);
                box(side < 0 ? 14 : 200,155,42,42,21,snow,6);
            }
            line(128,159,128,206,6,ink);
        } else {
            box(66,147,124,59,28,snow,6);
            for (int i = -2; i <= 2; ++i) {
                int h = i == 0 ? 14 : (i == 1 || i == -1 ? 9 : 4);
                line(128+15*i,176-h,128+15*i,176+h,7,teal);
            }
        }
    }
    void draw(Icon id, bool stop) const {
        switch (id) {
        case Icon::Reader: case Icon::Voice: robot(id == Icon::Reader, stop); break;
        case Icon::Tomato:
            spark(24,85,11); spark(218,46,13);
            box(37,40,182,166,75,0xFF7863,7);
            line(128,49,138,8,9,teal);
            line(128,48,92,23,15,teal); line(128,48,166,28,15,teal);
            line(128,48,107,53,11,teal); line(128,48,150,53,11,teal);
            box(69,66,118,118,59,snow,6);
            line(128,88,128,125,8,ink); line(128,125,155,139,8,ink);
            box(118,115,20,20,10,0xFF7863,4);
            break;
        case Icon::Settings:
            spark(24,44,12); spark(232,168,10);
            box(39,20,178,176,42,snow,7);
            for (int i=0;i<3;++i) {
                const int yy=64+45*i;
                line(70,yy,186,yy,8,ink);
                box((i==1 ? 155 : 93)-17,yy-17,34,34,17,i==1?gold:0xABABF8,6);
            }
            break;
        case Icon::Cards:
            for (int y0 : {19,27}) {
                line(4,y0,20,y0+9,3,violet); line(20,y0+9,36,y0,3,violet);
            }
            line(4,12,20,4,3,violet); line(20,4,36,12,3,violet);
            line(4,12,20,20,3,violet); line(20,20,36,12,3,violet);
            break;
        case Icon::Pen:
            line(8,30,31,7,11,sienna); line(8,30,31,7,5,0xFFCB78);
            line(4,35,7,31,4,sienna); line(22,34,36,34,3,sienna);
            break;
        case Icon::Date: case Icon::Check:
            box(3,6,34,31,6,0xEBFAF4,3,teal);
            if (id == Icon::Date) {
                line(5,14,34,14,3,teal); line(12,3,12,9,3,teal); line(28,3,28,9,3,teal);
            }
            line(13,24,18,29,3,teal); line(18,29,27,20,3,teal);
            break;
        case Icon::Book:
            box(2,6,19,27,4,0xE8F9F5,3,teal); box(19,6,19,27,4,0xE8F9F5,3,teal);
            line(20,10,20,35,3,teal); break;
        case Icon::Arrow:
            line(15,7,27,20,5,ink); line(27,20,15,33,5,ink); break;
        case Icon::Coin:
            box(2,2,36,36,18,0xFFDA78,3,0xB57816);
            line(20,14,20,26,5,0x995912); break;
        }
    }
};

inline lv_obj_t* add(lv_obj_t* parent, Icon id, int x, int y, int width) {
    auto* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, id <= Icon::Settings ? (width * 210 + 255) / 256 : width);
    lv_obj_add_event_cb(object, [](lv_event_t* e) {
        const auto kind = static_cast<Icon>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
        auto* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
        lv_area_t bounds;
        lv_obj_get_coords(obj, &bounds);
        Brush{lv_event_get_layer(e), bounds.x1, bounds.y1, lv_obj_get_width(obj),
              kind <= Icon::Settings ? 256 : 40}.draw(kind, lv_obj_has_state(obj, LV_STATE_CHECKED));
    }, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
    return object;
}

inline lv_obj_t* shortcut(lv_obj_t* parent, int x, Icon id, const char* title,
                          void (*style)(lv_obj_t*, int), lv_obj_t** title_label) {
    auto* btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_pos(btn, x, (id == Icon::Settings || id == Icon::Voice) ? 324 : 96);
    lv_obj_set_size(btn, 324, 208);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    const auto bg = id == Icon::Tomato ? 0xFFE9CB : id == Icon::Settings ? 0xE7E6FC :
                    id == Icon::Voice ? 0x096D65 : 0xCEF2E8;
    lv_obj_set_style_radius(btn, 32, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_70, LV_STATE_PRESSED);
    add(btn, id, 80, 12, 164);
    auto* label = lv_label_create(btn);
    style(label, 384);
    lv_obj_set_style_text_color(label, lv_color_hex(id == Icon::Voice ? snow :
        id == Icon::Settings ? violet : id == Icon::Tomato ? sienna : teal), LV_PART_MAIN);
    lv_label_set_text(label, title);
    lv_obj_align(label, LV_ALIGN_BOTTOM_MID, 0, -14);
    if (title_label) *title_label = label;
    return btn;
}
}  // namespace study_art
