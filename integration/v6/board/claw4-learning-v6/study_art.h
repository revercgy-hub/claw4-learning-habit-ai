#pragma once

#include <lvgl.h>
#include <cstdint>
#include <cstdio>
#include <ctime>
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
// Home-only clock. Draw at native panel resolution without enlarging a bitmap font.
struct IdleClock {
    lv_obj_t *root = nullptr, *date = nullptr, *tip = nullptr, *battery = nullptr;
    int hour = -1, minute = -1, day = -1, pct = -2;
    bool night = false;

    void build(lv_obj_t* parent, void (*style)(lv_obj_t*, int)) {
        root = lv_obj_create(parent);
        lv_obj_remove_style_all(root);
        lv_obj_set_size(root, 720, 720);
        lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(root, [](lv_event_t* event) {
            auto* self = static_cast<IdleClock*>(lv_event_get_user_data(event));
            lv_area_t bounds;
            lv_obj_get_coords(self->root, &bounds);
            self->draw({lv_event_get_layer(event), bounds.x1, bounds.y1, 720, 720});
        }, LV_EVENT_DRAW_MAIN, this);
        lv_obj_add_event_cb(root, [](lv_event_t* e) {
            auto* obj = static_cast<lv_obj_t*>(lv_event_get_target(e));
            lv_display_trigger_activity(lv_obj_get_display(obj));
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }, LV_EVENT_CLICKED, nullptr);
        auto label = [&](int x, int y, int width, int size) {
            auto* l = lv_label_create(root);
            lv_obj_set_pos(l, x, y);
            lv_obj_set_width(l, width);
            lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
            style(l, size);
            return l;
        };
        date = label(152, 51, 416, 384);
        battery = label(593, 59, 82, 256);
        tip = label(140, 643, 440, 256);
        lv_obj_set_style_text_color(tip, lv_color_hex(snow), 0);
        lv_label_set_text(tip, "轻触屏幕，返回首页");
    }

    void update(const std::tm& local, int level) {
        if (pct != level) {
            pct = level;
            char value[12] = "--%";
            if (pct >= 0) std::snprintf(value, sizeof(value), "%d%%", pct);
            lv_label_set_text(battery, value);
        }
        if (local.tm_hour == hour && local.tm_min == minute && local.tm_mday == day) return;
        hour = local.tm_hour; minute = local.tm_min; day = local.tm_mday;
        night = hour >= 18 || hour < 6;
        const char* weekday[] = {"日","一","二","三","四","五","六"};
        char text[64];
        std::snprintf(text, sizeof(text), "%d月%d日   星期%s", local.tm_mon+1, day, weekday[local.tm_wday]);
        lv_label_set_text(date, text);
        for (auto* label : {date,battery})
            lv_obj_set_style_text_color(label, lv_color_hex(night ? snow : ink), 0);
        lv_obj_invalidate(root);
    }

    static void digit(const Brush& b, int x, int n, uint32_t color) {
        // Rounded strokes, with an open gap between each segment.
        constexpr unsigned masks[] = {63,6,91,79,102,109,125,7,127,111};
        const unsigned mask = masks[n];
        if (n == 1) {
            b.line(x+29,195,x+56,171,21,color);
            b.line(x+56,171,x+56,313,22,color);
            b.line(x+25,313,x+83,313,21,color);
            return;
        }
        for (int i=0;i<3;++i)
            if (mask & (i == 0 ? 1 : i == 1 ? 64 : 8))
                b.line(x+24,171+i*71,x+80,171+i*71,21,color);
        for (int i=0;i<2;++i) {
            if (mask & (2<<i)) b.line(x+98,188+i*71,x+98,225+i*71,21,color);
            if (mask & (32>>i)) b.line(x+6,188+i*71,x+6,225+i*71,21,color);
        }
    }

    void draw(const Brush& b) const {
        if (hour < 0) return;
        const auto sky = night ? 0x16364B : 0xDDF6EF;
        b.box(0,0,720,720,0,sky);
        if (night) {
            b.box(57,38,61,61,31,0xFFDC84);
            b.box(76,27,53,53,27,sky);
            b.spark(120,55,6);
        } else {
            b.box(62,47,48,48,24,gold);
            for (int i : {-1,1}) {
                b.line(86+32*i,71,86+40*i,71,5,gold);
                b.line(86,71+32*i,86,71+40*i,5,gold);
            }
        }
        b.box(41,132,292,236,40,night ? 0x0D2637 : 0xB6E2D8);
        b.box(387,132,292,236,40,night ? 0x0D2637 : 0xB6E2D8);
        b.box(41,124,292,236,40,snow);
        b.box(387,124,292,236,40,night ? 0xBDF2E1 : 0x106E65);
        digit(b,70,hour/10,ink); digit(b,199,hour%10,ink);
        digit(b,416,minute/10,night ? teal : snow); digit(b,545,minute%10,night ? teal : snow);
        for (int y : {206,260}) b.box(350,y,20,20,10,gold);
        // Two overlapping hills and a little reader at the horizon.
        b.box(-220,448,780,650,320,night ? 0x195B66 : 0x9CDCCB);
        b.box(299,427,700,680,332,night ? 0x21787B : 0x6BC1B1);
        b.box(-160,548,1040,440,220,night ? 0x0C5259 : 0x08756A);
        b.spark(91,414,12); b.spark(593,450,13); b.spark(663,398,6);
        for (int x : {124,191,524,627}) {
            int y=501+(x%67);
            b.line(x,y,x,y+48,5,0x08574F);
            b.line(x,y+32,x-14,y+21,9,0x9EF0CB);
            b.line(x,y+27,x+12,y+17,9,0x9EF0CB);
            b.box(x-10,y-9,20,20,10,x%2 ? gold : 0xFFACA3);
        }
        Brush{b.layer,b.x+222,b.y+383,276,256}.robot(true,false);
        b.box(227,631,266,55,28,night ? 0x123D4F : 0x08574F);
    }
};
}  // namespace study_art
