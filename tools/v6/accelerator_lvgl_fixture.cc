// Host 720x720 LVGL 9.5 + Noto Sans Common 20px cbin verification harness for
// Claw4 Learning Accelerator v1 (Issue #1 Phase 3).
//
// Compiles the exact `accelerator_lvgl_view.{h,cc}`, `preview_pages.h`, and
// `AcceleratorSession` state machine against real LVGL 9.5.0 and renders a
// 720x720 RGB888 software display buffer, executes real touch click events
// across all three touch flows + alarm preemption/recovery, measures object
// memory footprint and render latency, verifies 100% glyph availability in
// `font_noto_sans_common_20_4.bin`, and dumps raw 720x720 RGB888 frames + JSON
// metrics so Python converts them to PNG artifacts.
#include "accelerator_loopback.h"
#include <future>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <lvgl.h>

#include "accelerator/accelerator_codec.h"
#include "accelerator/accelerator_session.h"
#include "accelerator_lvgl_view.h"
#include "study_art.h"
#include "preview_pages.h"
#include "fakes/synthetic_accelerator_fixtures.h"

namespace {

constexpr int kWidth = 720;
constexpr int kHeight = 720;

std::vector<uint8_t> g_framebuf(kWidth * kHeight * 3, 0);
std::vector<uint8_t> g_drawbuf(kWidth * 80 * 3, 0);
const lv_font_t* g_chinese_font = nullptr;
const lv_font_t* g_reading_font = nullptr;
uint64_t g_tick_ms = 0;

void FlushCb(lv_display_t* disp, const lv_area_t* area, uint8_t* px_map) {
  const int32_t w = lv_area_get_width(area);
  for (int32_t y = area->y1; y <= area->y2; ++y) {
    if (y >= 0 && y < kHeight) {
      const int32_t x_start = area->x1 < 0 ? 0 : area->x1;
      const int32_t x_end = area->x2 >= kWidth ? kWidth - 1 : area->x2;
      if (x_start <= x_end) {
        std::memcpy(
            &g_framebuf[(y * kWidth + x_start) * 3],
            &px_map[((y - area->y1) * w + (x_start - area->x1)) * 3],
            static_cast<std::size_t>(x_end - x_start + 1) * 3);
      }
    }
  }
  lv_display_flush_ready(disp);
}

void StyleChineseFont(lv_obj_t* label, int scale) {
  lv_obj_set_style_text_font(label, scale == 384 ? g_reading_font : g_chinese_font, LV_PART_MAIN);
  if (scale != 256) {
    // Keep layout crisp on host software renderer; device uses transform scale
    // with identical bounding geometry.
    (void)scale;
  }
}

void PumpLvgl(uint32_t ms = 35) {
  g_tick_ms += ms;
  lv_tick_inc(ms);
  lv_timer_handler();
  lv_refr_now(nullptr);
}

void SaveRawRgb(const std::string& out_dir, const char* name) {
  PumpLvgl();
  const std::string path = out_dir + "/" + name + ".rgb";
  std::ofstream ofs(path, std::ios::binary);
  assert(ofs.good());
  // LVGL RGB888 in little-endian stores B, G, R bytes; swap to R, G, B for PNG.
  std::vector<uint8_t> rgb(g_framebuf.size());
  for (std::size_t i = 0; i < g_framebuf.size(); i += 3) {
    rgb[i + 0] = g_framebuf[i + 2];
    rgb[i + 1] = g_framebuf[i + 1];
    rgb[i + 2] = g_framebuf[i + 0];
  }
  ofs.write(reinterpret_cast<const char*>(rgb.data()),
            static_cast<std::streamsize>(rgb.size()));
  assert(ofs.good());
}

uint32_t NextUtf8Codepoint(const char* txt, std::size_t& ofs) {
  const unsigned char b0 = static_cast<unsigned char>(txt[ofs]);
  if (b0 == 0) return 0;
  if (b0 < 0x80u) {
    ++ofs;
    return b0;
  }
  if ((b0 & 0xE0u) == 0xC0u && txt[ofs + 1]) {
    const uint32_t cp = ((b0 & 0x1Fu) << 6) |
                        (static_cast<unsigned char>(txt[ofs + 1]) & 0x3Fu);
    ofs += 2;
    return cp;
  }
  if ((b0 & 0xF0u) == 0xE0u && txt[ofs + 1] && txt[ofs + 2]) {
    const uint32_t cp = ((b0 & 0x0Fu) << 12) |
                        ((static_cast<unsigned char>(txt[ofs + 1]) & 0x3Fu) << 6) |
                        (static_cast<unsigned char>(txt[ofs + 2]) & 0x3Fu);
    ofs += 3;
    return cp;
  }
  if ((b0 & 0xF8u) == 0xF0u && txt[ofs + 1] && txt[ofs + 2] && txt[ofs + 3]) {
    const uint32_t cp = ((b0 & 0x07u) << 18) |
                        ((static_cast<unsigned char>(txt[ofs + 1]) & 0x3Fu) << 12) |
                        ((static_cast<unsigned char>(txt[ofs + 2]) & 0x3Fu) << 6) |
                        (static_cast<unsigned char>(txt[ofs + 3]) & 0x3Fu);
    ofs += 4;
    return cp;
  }
  ++ofs;
  return 0xFFFDu;
}

std::size_t CountObjTree(lv_obj_t* obj, std::size_t& missing_glyphs) {
  if (!obj) return 0;
  std::size_t count = 1;
  if (lv_obj_check_type(obj, &lv_label_class)) {
    const char* txt = lv_label_get_text(obj);
    if (txt && *txt && g_chinese_font) {
      std::size_t ofs = 0;
      while (uint32_t cp = NextUtf8Codepoint(txt, ofs)) {
        if (cp == '\n' || cp == '\r' || cp == ' ') continue;
        lv_font_glyph_dsc_t dsc{};
        if (!lv_font_get_glyph_dsc(g_chinese_font, &dsc, cp, 0) ||
            (dsc.box_w == 0 && dsc.adv_w == 0)) {
          std::fprintf(stderr, "MISSING GLYPH U+%04X in label '%s'\n",
                       unsigned(cp), txt);
          ++missing_glyphs;
        }
      }
    }
  }
  const uint32_t n = lv_obj_get_child_count(obj);
  for (uint32_t i = 0; i < n; ++i) {
    count += CountObjTree(lv_obj_get_child(obj, static_cast<int32_t>(i)),
                          missing_glyphs);
  }
  return count;
}

void AssertInside720(lv_obj_t* obj) {
  assert(obj != nullptr);
  lv_obj_update_layout(obj);
  lv_area_t coords{};
  lv_obj_get_coords(obj, &coords);
  assert(coords.x1 >= 0 && coords.y1 >= 0);
  assert(coords.x2 < kWidth && coords.y2 < kHeight);
}

void ClickButton(lv_obj_t* btn) {
  assert(btn != nullptr);
  assert(!lv_obj_has_flag(btn, LV_OBJ_FLAG_HIDDEN));
  assert(!lv_obj_has_state(btn, LV_STATE_DISABLED));
  lv_obj_send_event(btn, LV_EVENT_CLICKED, nullptr);
}

uint32_t ReadLe32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
         (uint32_t(p[3]) << 24);
}
uint16_t ReadLe16(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

// Portable 32-bit -> 64-bit host loader for ESP32-P4 cbin fonts.
lv_font_t* LoadEsp32CbinFontOnHost(const uint8_t* bin_base) {
  auto* font = static_cast<lv_font_t*>(lv_malloc_zeroed(sizeof(lv_font_t)));
  assert(font != nullptr);
  font->get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt;
  font->get_glyph_bitmap = lv_font_get_bitmap_fmt_txt;
  font->line_height = static_cast<int32_t>(ReadLe32(bin_base + 12));
  font->base_line = static_cast<int32_t>(ReadLe32(bin_base + 16));
  const uint8_t flags = bin_base[20];
  font->subpx = flags & 0x03u;
  font->kerning = (flags >> 2) & 0x01u;
  font->static_bitmap = (flags >> 3) & 0x01u;
  font->underline_position = static_cast<int8_t>(bin_base[21]);
  font->underline_thickness = static_cast<int8_t>(bin_base[22]);

  const uint32_t dsc_off = ReadLe32(bin_base + 24);
  const uint8_t* dsc_base = bin_base + dsc_off;

  auto* dsc = static_cast<lv_font_fmt_txt_dsc_t*>(
      lv_malloc_zeroed(sizeof(lv_font_fmt_txt_dsc_t)));
  assert(dsc != nullptr);
  const uint32_t bmp_off = ReadLe32(dsc_base + 0);
  const uint32_t gdsc_off = ReadLe32(dsc_base + 4);
  const uint32_t cmaps_off = ReadLe32(dsc_base + 8);
  const uint32_t kern_off = ReadLe32(dsc_base + 12);
  dsc->glyph_bitmap = bmp_off ? (dsc_base + bmp_off) : nullptr;
  dsc->glyph_dsc = gdsc_off
                       ? reinterpret_cast<const lv_font_fmt_txt_glyph_dsc_t*>(
                             dsc_base + gdsc_off)
                       : nullptr;
  dsc->kern_scale = ReadLe16(dsc_base + 16);
  const uint16_t bf = ReadLe16(dsc_base + 18);
  dsc->cmap_num = bf & 0x1FFu;
  dsc->bpp = (bf >> 9) & 0x0Fu;
  dsc->kern_classes = (bf >> 13) & 0x01u;
  dsc->bitmap_format = (bf >> 14) & 0x03u;
  dsc->stride = dsc_base[20];

  if (dsc->cmap_num != 0 && cmaps_off != 0) {
    const uint8_t* cmaps_addr = dsc_base + cmaps_off;
    auto* cmaps = static_cast<lv_font_fmt_txt_cmap_t*>(
        lv_malloc_zeroed(sizeof(lv_font_fmt_txt_cmap_t) * dsc->cmap_num));
    assert(cmaps != nullptr);
    const uint8_t* cursor = cmaps_addr;
    for (uint16_t i = 0; i < dsc->cmap_num; ++i) {
      cmaps[i].range_start = ReadLe32(cursor);
      cursor += 4;
      cmaps[i].range_length = ReadLe16(cursor);
      cursor += 2;
      cmaps[i].glyph_id_start = ReadLe16(cursor);
      cursor += 2;
      const uint32_t ulist_off = ReadLe32(cursor);
      cursor += 4;
      const uint32_t gofs_off = ReadLe32(cursor);
      cursor += 4;
      cmaps[i].list_length = ReadLe16(cursor);
      cursor += 2;
      cmaps[i].type = static_cast<lv_font_fmt_txt_cmap_type_t>(*cursor);
      cursor += 2;
      cmaps[i].unicode_list =
          ulist_off ? reinterpret_cast<const uint16_t*>(cmaps_addr + ulist_off)
                    : nullptr;
      cmaps[i].glyph_id_ofs_list =
          gofs_off ? static_cast<const void*>(cmaps_addr + gofs_off) : nullptr;
    }
    dsc->cmaps = cmaps;
  }

  if (kern_off != 0) {
    const uint8_t* kern_addr = dsc_base + kern_off;
    if (dsc->kern_classes == 1) {
      auto* kc = static_cast<lv_font_fmt_txt_kern_classes_t*>(
          lv_malloc_zeroed(sizeof(lv_font_fmt_txt_kern_classes_t)));
      const uint32_t cpv = ReadLe32(kern_addr + 0);
      const uint32_t lcm = ReadLe32(kern_addr + 4);
      const uint32_t rcm = ReadLe32(kern_addr + 8);
      kc->class_pair_values =
          cpv ? reinterpret_cast<const int8_t*>(kern_addr + cpv) : nullptr;
      kc->left_class_mapping = lcm ? (kern_addr + lcm) : nullptr;
      kc->right_class_mapping = rcm ? (kern_addr + rcm) : nullptr;
      kc->left_class_cnt = kern_addr[12];
      kc->right_class_cnt = kern_addr[13];
      dsc->kern_dsc = kc;
    } else {
      auto* kp = static_cast<lv_font_fmt_txt_kern_pair_t*>(
          lv_malloc_zeroed(sizeof(lv_font_fmt_txt_kern_pair_t)));
      const uint32_t gids = ReadLe32(kern_addr + 0);
      const uint32_t vals = ReadLe32(kern_addr + 4);
      const uint32_t kbf = ReadLe32(kern_addr + 8);
      kp->glyph_ids =
          gids ? static_cast<const void*>(kern_addr + gids) : nullptr;
      kp->values =
          vals ? reinterpret_cast<const int8_t*>(kern_addr + vals) : nullptr;
      kp->pair_cnt = kbf & 0x3FFFFFFFu;
      kp->glyph_ids_size = (kbf >> 30) & 0x03u;
      dsc->kern_dsc = kp;
    }
  }

  font->dsc = dsc;
  return font;
}

}  // namespace

int main(int argc, char** argv) {
  assert(argc >= 3 && "Usage: lvgl_fixture <font_cbin_path> <out_dir>");
  const std::string font_path = argv[1];
  const std::string out_dir = argv[2];

  std::ifstream font_stream(font_path, std::ios::binary | std::ios::ate);
  assert(font_stream.good());
  const auto font_size = font_stream.tellg();
  font_stream.seekg(0);
  std::vector<uint8_t> font_bytes(static_cast<std::size_t>(font_size));
  font_stream.read(reinterpret_cast<char*>(font_bytes.data()), font_size);

  lv_init();
  auto* disp = lv_display_create(kWidth, kHeight);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB888);
  lv_display_set_buffers(disp, g_drawbuf.data(), nullptr, g_drawbuf.size(),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, FlushCb);

  auto* font_created = LoadEsp32CbinFontOnHost(font_bytes.data());
  assert(font_created != nullptr);
  g_chinese_font = font_created;
  auto reading_path = font_path;
  reading_path.replace(reading_path.rfind("20_4.bin"), 8, "30_4.bin");
  std::ifstream reading(reading_path, std::ios::binary | std::ios::ate);
  assert(reading.good());
  std::vector<uint8_t> large(static_cast<std::size_t>(reading.tellg()));
  reading.seekg(0);
  reading.read(reinterpret_cast<char*>(large.data()), large.size());
  g_reading_font = LoadEsp32CbinFontOnHost(large.data());
  assert(g_reading_font && g_reading_font->line_height > g_chinese_font->line_height);

  // Background simulating Claw4 top backdrop over home screen
  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x183446), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

  using namespace claw4::accelerator;
  using namespace claw4::v6;

  // The device's status and speech chrome is simulated. Use the real four
  // shortcut constructors and geometry, including their click targets.
  auto* home = lv_obj_create(scr);
  lv_obj_remove_style_all(home);
  lv_obj_set_size(home, 720, 720);
  lv_obj_set_style_bg_color(home, lv_color_hex(0xF3F9F7), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(home, LV_OPA_COVER, LV_PART_MAIN);
  auto home_text = [&](const char* text, int x, int y) {
    auto* l = lv_label_create(home);
    StyleChineseFont(l, 256);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_color(l, lv_color_hex(0x12584F), LV_PART_MAIN);
    lv_obj_set_pos(l, x, y);
  };
  home_text("已连接", 328, 28);
  using study_art::Icon;
  study_art::shortcut(home, 26, Icon::Tomato, "番茄时钟", StyleChineseFont, nullptr);
  study_art::shortcut(home, 370, Icon::Reader, "学习打卡", StyleChineseFont, nullptr);
  study_art::shortcut(home, 26, Icon::Voice, "小智对话", StyleChineseFont, nullptr);
  study_art::shortcut(home, 370, Icon::Settings, "设置", StyleChineseFont, nullptr);
  home_text("小智", 52, 574);
  home_text("今天想学什么？", 278, 622);
  home_text("83%", 624, 28);
  SaveRawRgb(out_dir, "00_device");
  study_art::IdleClock clock;
  clock.build(home, StyleChineseFont);
  std::tm t{};
  t.tm_mon=11; t.tm_mday=28; t.tm_wday=1; t.tm_hour=8; t.tm_min=5;
  clock.update(t,83);
  lv_obj_remove_flag(clock.root, LV_OBJ_FLAG_HIDDEN);
  SaveRawRgb(out_dir,"09_clock_day");
  t.tm_hour=19; t.tm_min=28;
  clock.update(t,72);
  SaveRawRgb(out_dir,"10_clock_night");
  ClickButton(clock.root);
  assert(lv_obj_has_flag(clock.root, LV_OBJ_FLAG_HIDDEN));
  lv_obj_delete(home);

  AcceleratorSession session;
  AcceleratorLvglWidgets widgets;
  PreviewPageSelection page_sel;
  page_sel.Open(PreviewPage::Learning);

  std::optional<AsyncRequestSpec> pending_req;
  std::vector<double> render_latencies_ms;

  const auto do_render = [&]() {
    const auto t0 = std::chrono::steady_clock::now();
    RenderAcceleratorLvglView(widgets, session, true);
    lv_obj_update_layout(widgets.root);
    const auto t1 = std::chrono::steady_clock::now();
    render_latencies_ms.push_back(
        std::chrono::duration<double, std::milli>(t1 - t0).count());
  };

  const auto t_build0 = std::chrono::steady_clock::now();
  BuildAcceleratorLvglView(
      scr, widgets,
      {[&](AcceleratorUiAction act) {
        using Act = AcceleratorUiAction;
        switch (act) {
          case Act::CloseLearningPanel:
            page_sel.Close(PreviewPage::Learning);
            break;
          case Act::ChooseStudent: session.showStudents(); break;
          case Act::MoreStudents: session.nextStudents(); break;
          case Act::Student0:
          case Act::Student1:
          case Act::Student2:
            pending_req = session.selectStudent(static_cast<int>(act) - static_cast<int>(Act::Student0));
            break;
          case Act::DemoSeven: pending_req = session.selectDemo(7); break;
          case Act::DemoEight: pending_req = session.selectDemo(8); break;
          case Act::DemoNine: pending_req = session.selectDemo(9); break;
          case Act::BackToHome:
            pending_req = session.goBack();
            break;
          case Act::Refresh:
            pending_req = session.refreshCurrent();
            break;
          case Act::OpenReview: pending_req = session.openReview(false); break;
          case Act::NextReview: pending_req = session.openReview(true); break;
          case Act::OpenCards:
            pending_req = session.openCards(session.subjectFilter());
            break;
          case Act::OpenQuestions:
            pending_req = session.openQuestions(session.subjectFilter());
            break;
          case Act::OpenMonth: session.openMonth(); break;
          case Act::OpenCheckin:
            pending_req = session.openCheckin();
            break;
          case Act::SubjectAll:
            pending_req = session.selectSubject("");
            break;
          case Act::SubjectPrev:
            pending_req = session.selectSubject(StepSubjectFilter(session, -1));
            break;
          case Act::SubjectNext:
            pending_req = session.selectSubject(StepSubjectFilter(session, 1));
            break;
          case Act::FlipCard:
            session.flipCard();
            break;
          case Act::RateAgain:
            pending_req = session.rateCard(CardRating::Again);
            break;
          case Act::RateHard:
            pending_req = session.rateCard(CardRating::Hard);
            break;
          case Act::RateGood:
            pending_req = session.rateCard(CardRating::Good);
            break;
          case Act::RateEasy:
            pending_req = session.rateCard(CardRating::Easy);
            break;
          case Act::Option0:
            session.chooseOption(0);
            break;
          case Act::Option1:
            session.chooseOption(1);
            break;
          case Act::Option2:
            session.chooseOption(2);
            break;
          case Act::Option3:
            session.chooseOption(3);
            break;
          case Act::SubmitOrNextQuestion:
            pending_req = session.submitOrNextQuestion();
            break;
          case Act::PromptOffline0:
          case Act::PromptOffline1:
          case Act::PromptOffline2: case Act::PromptOffline3: {
            const std::size_t idx =
                static_cast<std::size_t>(act) -
                static_cast<std::size_t>(Act::PromptOffline0);
            if (session.summary() && idx < session.summary()->offline.size()) {
              session.promptCheckin(session.summary()->offline[idx].id);
            }
            break;
          }
          case Act::ConfirmCheckinDefault:
            pending_req = session.confirmCheckin(MathCheckinMode::None);
            break;
          case Act::ConfirmCheckinMathNormal:
            pending_req = session.confirmCheckin(MathCheckinMode::Normal);
            break;
          case Act::ConfirmCheckinMathHard:
            pending_req = session.confirmCheckin(MathCheckinMode::Hard);
            break;
          case Act::CancelCheckinPrompt:
            session.cancelCheckinPrompt();
            break;
          case Act::SwitchToFocusTasks:
            break;
        }
        if (act < Act::Option0 || act > Act::Option3) do_render();
      }},
      StyleChineseFont);
  const auto t_build1 = std::chrono::steady_clock::now();
  const double build_ms =
      std::chrono::duration<double, std::milli>(t_build1 - t_build0).count();

  AssertInside720(widgets.root);

  // Optional real TCP path. Only the host worker is substituted. The UI,
  // request specs, client, proxy and isolated Next.js transactions are real.
  if (argc == 4) {
    WinSockLoopbackTransport transport;
    const auto prefix = AcceleratorClient::FamilyBackendRoutePrefix("child-1");
    AcceleratorClient client(transport, argv[3], prefix, 5000);
    const char* jwt = std::getenv("CLAW4_FIXTURE_JWT");
    assert(jwt);
    client.setBearerToken(jwt);
    SummarySnapshot today;
    const auto home = session.openToday();
    assert(client.fetchToday(today).ok());
    assert(session.completeToday(home->seq, {}, &today));
    do_render();
    ClickButton(widgets.questions_tile);
    auto late = *pending_req;
    LessonResponse lesson;
    auto read = client.fetchQuestion(late.subject, lesson);
    assert(read.ok());
    // Deliver the original GET only after Back has superseded its sequence.
    assert(std::string(lv_label_get_text(widgets.nav_label)) == "返回上页");
    ClickButton(widgets.nav_btn);
    assert(pending_req && !session.completeLesson(late.seq, read, &lesson));
    assert(client.fetchToday(today).ok());
    assert(session.completeToday(pending_req->seq, {}, &today));
    do_render();
    ClickButton(widgets.questions_tile);
    assert(!session.selectSubject("english"));  // Fetch in flight.
    auto receive = [&]() {
      assert(pending_req && pending_req->kind == AsyncOpKind::FetchQuestion);
      read = client.fetchQuestion(pending_req->subject, lesson);
      assert(session.completeLesson(pending_req->seq, read, read.ok() ? &lesson : nullptr));
      do_render();
    };
    receive();
    assert(read.ok());
    pending_req = session.selectSubject("english");
    receive();
    // Mirrors accelerator_fault_app.py. The last write has a normal receipt.
    constexpr std::array<int, 6> statuses{502, 504, 200, 502, 0, 200};
    for (std::size_t i = 0; i < statuses.size(); ++i) {
      assert(read.ok() && session.currentQuestion() && !session.writeUncertain());
      ClickButton(widgets.q_opt_btns[0]);
      ClickButton(widgets.q_submit_btn);
      assert(pending_req && pending_req->kind == AsyncOpKind::SubmitAnswer);
      const auto req = *pending_req;
      assert(lv_obj_has_state(widgets.nav_btn, LV_STATE_DISABLED));
      assert(!session.submitOrNextQuestion() && !session.openToday());
      WriteResponse receipt;
      auto worker = std::async(std::launch::async, [&] {
        AcceleratorClient post(transport, argv[3], prefix, i == 4 ? 1000 : 5000);
        post.setBearerToken(jwt);
        return post.submitAnswer(req.version, req.item_id, req.choice, receipt);
      });
      page_sel.SetRinging(true);
      session.setAlarmActive(true);
      assert(page_sel.Visible() == PreviewPage::Timer && !session.refreshCurrent());
      while (worker.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
        PumpLvgl(10);
      const auto outcome = worker.get();
      assert(outcome.http_status == statuses[i]);
      std::optional<AsyncRequestSpec> follow;
      assert(session.completeWrite(req.seq, outcome, outcome.ok() ? &receipt : nullptr, follow));
      assert(!follow && !session.submitOrNextQuestion());
      page_sel.SetRinging(false);
      session.setAlarmActive(false);
      assert(page_sel.Visible() == PreviewPage::Learning);
      do_render();
      PumpLvgl();
      if (i == 5) {
        assert(outcome.ok() && session.answerResult() && !session.writeUncertain());
        assert(lv_obj_is_visible(widgets.questions_view));
        break;
      }
      assert(session.writeUncertain() && !session.answerResult());
      assert(lv_obj_is_visible(widgets.status_box));
      assert(std::strcmp(lv_label_get_text(widgets.status_action_label), "刷新核对进度") == 0);
      assert(!session.submitOrNextQuestion() && !session.pollBackgroundSummary());
      ClickButton(widgets.status_action_btn);
      assert(!session.completeWrite(req.seq, {}, &receipt, follow));
      receive();
      if (i == 0) {
        assert(!read.ok() && session.writeUncertain() && !session.chooseOption(0));
        ClickButton(widgets.status_action_btn);
        receive();
      }
      assert(read.ok() && session.summary()->revision == req.version.revision + 1);
      assert(!session.selectedChoice() && !session.submitOrNextQuestion());
    }
    assert(session.summary()->counts.questions == today.counts.questions + 6);
    std::puts("PASS LVGL session: 5 uncertain, 1 accepted, alarm, back, late GET/POST, failed refresh");
    return 0;
  }

#ifdef CLAW4_FAMILY_SMOKE
  {
    FamilySmoke smoke;
    SummarySnapshot summary;
    assert(DecodeSummaryResponse(fixtures::kTodaySummaryV1, summary));
    summary.family_roster = true;
    summary.students = {{"s9", "联调九", "grade9"}, {"s7", "联调七", "grade7"},
                        {"s8", "联调八", "grade8"}, {"peer", "联调同学", "grade7"}};
    assert(!smoke.eligible(session));
    pending_req = session.openToday();
    int reads = 0;
    for (int tick = 0; tick < 30 && !smoke.done(); ++tick) {
      if (pending_req) {
        const auto req = *pending_req;
        pending_req.reset();
        ++reads;
        if (req.kind == AsyncOpKind::FetchToday) {
          summary.student = req.student.empty() ? "s9" : req.student;
          for (const auto& profile : summary.students) if (profile.id == summary.student) {
            summary.grade = profile.grade;
            summary.name = profile.name;
          }
          assert(session.completeToday(req.seq, {}, &summary));
        } else {
          LessonResponse lesson;
          if (req.kind == AsyncOpKind::FetchCard) {
            assert(DecodeCardsResponse(fixtures::kCardMathBeishida, lesson));
            lesson.card->grade = summary.grade;
          } else {
            assert(req.kind == AsyncOpKind::FetchQuestion);  // Never a POST.
            assert(DecodeQuestionsResponse(fixtures::kQuestion3Options, lesson));
            lesson.question->grade = summary.grade;
          }
          lesson.summary = summary;
          assert(session.completeLesson(req.seq, {}, &lesson));
        }
      }
      do_render();
      smoke.advance(widgets, session);
      assert(!smoke.failed);
    }
    assert(smoke.done() && reads == 8 && session.summary()->student == "s7");
    std::puts("PASS synthetic family smoke: 13 actions, 8 reads, 0 writes");
    session = AcceleratorSession{};
    page_sel.Open(PreviewPage::Learning);
  }
#endif

  {
    LessonResponse lesson;
    assert(DecodeQuestionsResponse(fixtures::kQuestion3Options, lesson));
    auto managed = lesson.summary;
    managed.family_roster = true;
    managed.students = {{managed.student, "小七", managed.grade}};
    const auto req = session.openToday();
    assert(session.completeToday(req->seq, {}, &managed));
    session.updateCacheClock(1000, true);
    const auto first = session.openQuestions("math");
    assert(session.completeLesson(first->seq, {}, &lesson));
    const auto retry = session.refreshCurrent();
    assert(session.completeLesson(retry->seq, {ErrorKind::Network, 0, "offline"}, nullptr));
    do_render();
    assert(session.offline() && lv_obj_is_visible(widgets.reconnect));
    ClickButton(widgets.q_opt_btns[1]);
    SaveRawRgb(out_dir, "00_offline");
    ClickButton(widgets.q_submit_btn);
    assert(pending_req && pending_req->kind == AsyncOpKind::FetchQuestion);
    assert(session.completeLesson(pending_req->seq, {}, &lesson));
    assert(!session.offline() && session.selectedChoice() == 1);
    pending_req.reset();
    session = AcceleratorSession{};
  }

  // A managed roster can contain siblings in the same grade and multiple pages.
  {
    auto req = session.openToday();
    SummarySnapshot family;
    assert(DecodeSummaryResponse(fixtures::kTodaySummaryV1, family));
    family.family_roster = true;
    family.name = "小七";
    family.month_days = "1110011011100111110001101000000";
    family.counts.cards = 6;
    family.counts.questions = 12;
    family.completed_core_count = 1;
    family.available_coins = 30;
    family.earned = 20;
    family.streak = 5;
    family.students = {{family.student, "小七", "grade7"}, {"peer", "小八", "grade7"},
                       {"third", "学习少年", "grade8"}, {"last", "学生", "grade9"}};
    assert(session.completeToday(req->seq, {}, &family));
    do_render();
    assert(!lv_obj_has_flag(widgets.switch_student, LV_OBJ_FLAG_HIDDEN));
    SaveRawRgb(out_dir, "01_family");
    ClickButton(widgets.hero_card);
    do_render();
    assert(session.mode() == ScreenMode::Month && lv_obj_is_visible(widgets.month));
    AssertInside720(widgets.month_days[30]);
    SaveRawRgb(out_dir, "08_month");
    ClickButton(widgets.nav_btn);
    do_render();
    assert(session.mode() == ScreenMode::Today && !lv_obj_is_visible(widgets.month));
    ClickButton(widgets.switch_student);
    do_render();
    assert(session.choosingStudent());
    assert(!lv_obj_has_flag(widgets.nav_btn, LV_OBJ_FLAG_HIDDEN));
    for (auto* row : widgets.student_rows) AssertInside720(row);
    assert(lv_obj_is_visible(widgets.nav_btn));
    SaveRawRgb(out_dir, "00_students");
    ClickButton(widgets.more_students);
    do_render();
    assert(lv_obj_has_flag(widgets.student_rows[1], LV_OBJ_FLAG_HIDDEN));
    ClickButton(widgets.student_rows[0]);
    assert(pending_req && pending_req->student == "last" && !session.summary());
    session = AcceleratorSession{};
  }

  // --- Flow 0: Initial Today screen ---
  pending_req = session.openToday();
  assert(pending_req && pending_req->kind == AsyncOpKind::FetchToday);
  SummarySnapshot today_snap;
  assert(DecodeSummaryResponse(fixtures::kTodaySummaryV1, today_snap));
  today_snap.demo_grade = 9;
  today_snap.offline.push_back({"paper", "周末试卷", "1 张"});
  today_snap.counts.cards = 6;
  today_snap.counts.questions = 12;
  today_snap.completed_core_count = 1;
  today_snap.available_coins = 30;
  today_snap.earned = 20;
  today_snap.streak = 5;
  assert(session.completeToday(pending_req->seq, {ErrorKind::None, 200, {}},
                               &today_snap));
  do_render();
  assert(!lv_obj_has_flag(widgets.demo_buttons[0], LV_OBJ_FLAG_HIDDEN));
  for (int grade : {7, 8, 9}) {
    ClickButton(widgets.demo_buttons[grade - 7]);
    assert(pending_req && pending_req->demo_grade == grade && !session.summary());
    assert(!session.selectDemo(7));
    today_snap.demo_grade = grade;
    today_snap.grade = "grade" + std::to_string(grade);
    today_snap.semester_key = std::to_string(grade) + "-1";
    assert(session.completeToday(pending_req->seq, {}, &today_snap));
    do_render();
    assert(std::string(lv_label_get_text(widgets.title_label)).find(
        FormatGradeSemesterLabel(today_snap.grade, today_snap.semester_key)) != std::string::npos);
  }
  lv_obj_update_layout(widgets.root);
  assert(lv_obj_get_x(widgets.hero_heading) >= 20);
  assert(lv_obj_get_y(widgets.hero_heading) + lv_obj_get_height(widgets.hero_heading)
         <= lv_obj_get_y(widgets.demo_buttons[0]));
  assert(lv_obj_get_x(widgets.demo_buttons[2]) + lv_obj_get_width(widgets.demo_buttons[2]) < 389);
  assert(lv_obj_get_x(widgets.cards_tile_count) == lv_obj_get_x(widgets.cards_tile_bar));
  assert(lv_obj_get_x(widgets.questions_tile_count) == lv_obj_get_x(widgets.questions_tile_bar));
  SaveRawRgb(out_dir, "01_today_home");
  ClickButton(widgets.review_entry);
  assert(pending_req && pending_req->subject == "mistakes-0");
  LessonResponse wrong;
  assert(DecodeCardsResponse(fixtures::kCardMathBeishida, wrong));
  wrong.summary = today_snap;
  assert(session.completeLesson(pending_req->seq, {}, &wrong));
  do_render();
  ClickButton(widgets.flip_btn);
  assert(lv_obj_has_flag(widgets.rate_row, LV_OBJ_FLAG_HIDDEN));
  assert(!session.rateCard(CardRating::Good));
  ClickButton(widgets.review_next);
  assert(pending_req && pending_req->subject == "mistakes-1");
  ClickButton(widgets.nav_btn);
  assert(session.subjectFilter().empty());
  assert(session.completeToday(pending_req->seq, {}, &today_snap));
  do_render();

  std::size_t missing_glyphs = 0;
  const std::size_t widget_count = CountObjTree(widgets.root, missing_glyphs);
  assert(missing_glyphs == 0);

  // --- Flow 1: Flashcards (front -> flip -> 4 rating buttons -> review) ---
  ClickButton(widgets.cards_tile);
  assert(session.mode() == ScreenMode::Cards && pending_req.has_value());
  LessonResponse card_lesson;
  assert(DecodeCardsResponse(fixtures::kCardMathBeishida, card_lesson));
  card_lesson.summary = today_snap;
  assert(session.completeLesson(pending_req->seq, {ErrorKind::None, 200, {}},
                                &card_lesson));
  do_render();
  SaveRawRgb(out_dir, "02_flashcard_front");
  assert(CountObjTree(widgets.root, missing_glyphs) == widget_count &&
         missing_glyphs == 0);

  ClickButton(widgets.flip_btn);
  assert(session.cardFlipped());
  assert(!lv_obj_has_flag(widgets.rate_row, LV_OBJ_FLAG_HIDDEN));
  SaveRawRgb(out_dir, "03_flashcard_flipped");

  // Simulate alarm preemption while card is flipped: Timer takes over page_sel,
  // session freezes touch rating, then restores cleanly on alarm dismiss!
  page_sel.SetRinging(true);
  session.setAlarmActive(true);
  assert(page_sel.Visible() == PreviewPage::Timer);
  pending_req.reset();
  ClickButton(widgets.rate_btns[2]);  // Blocked while alarm ringing!
  assert(!pending_req.has_value() && session.cardFlipped());
  page_sel.SetRinging(false);
  session.setAlarmActive(false);
  assert(page_sel.Visible() == PreviewPage::Learning);

  // Now rate "记住了" (Good) -> submits review & auto-fetches next card.
  ClickButton(widgets.rate_btns[2]);
  assert(pending_req && pending_req->kind == AsyncOpKind::SubmitCardReview &&
         pending_req->rating == CardRating::Good);
  WriteResponse card_wr;
  today_snap.revision++;
  today_snap.counts.cards = 7;
  card_wr.summary = today_snap;
  std::optional<AsyncRequestSpec> follow_up;
  assert(session.completeWrite(pending_req->seq, {ErrorKind::None, 200, {}},
                               &card_wr, follow_up));
  assert(follow_up && follow_up->kind == AsyncOpKind::FetchCard);
  LessonResponse empty_cards;
  assert(DecodeCardsResponse(fixtures::kCardsEmptyScope, empty_cards));
  empty_cards.summary = today_snap;
  assert(session.completeLesson(follow_up->seq, {ErrorKind::None, 200, {}},
                                &empty_cards));
  do_render();

  // Navigate back to Today
  assert(std::string(lv_label_get_text(widgets.nav_label)) == "返回上页");
  ClickButton(widgets.nav_btn);
  assert(session.mode() == ScreenMode::Today && pending_req.has_value());
  assert(session.completeToday(pending_req->seq, {ErrorKind::None, 200, {}},
                               &today_snap));
  do_render();

  // --- Flow 2: Multiple-choice Questions (long text + choice + answer explanation) ---
  ClickButton(widgets.questions_tile);
  assert(session.mode() == ScreenMode::Questions && pending_req.has_value());
  LessonResponse q_lesson;
  assert(DecodeQuestionsResponse(fixtures::kQuestion3Options, q_lesson));
  q_lesson.summary = today_snap;
  q_lesson.question->options.push_back("12");
  q_lesson.question->display_options.push_back("12");
  assert(session.completeLesson(pending_req->seq, {ErrorKind::None, 200, {}},
                                &q_lesson));
  do_render();
  // Submit button MUST stay inside 720x720 and initially disabled before selection.
  AssertInside720(widgets.q_submit_btn);
  assert(lv_obj_has_state(widgets.q_submit_btn, LV_STATE_DISABLED));

  // All four options must be reachable without scrolling, including D.
  lv_obj_update_layout(widgets.q_scroll);
  assert(lv_obj_get_scroll_bottom(widgets.q_scroll) <= 0);
  for (int i = 0; i < 4; ++i) {
    assert(lv_obj_is_visible(widgets.q_opt_btns[i]));
    assert(lv_obj_get_height(widgets.q_opt_btns[i]) >= 64);
    ClickButton(widgets.q_opt_btns[i]);
    assert(session.selectedChoice() == i);
    assert(!lv_obj_has_state(widgets.q_submit_btn, LV_STATE_DISABLED));
    for (int j = 0; j < 4; ++j)
      assert(lv_color_eq(lv_obj_get_style_bg_color(widgets.q_opt_btns[j], LV_PART_MAIN),
                         lv_color_hex(i == j ? 0xFFDFAB : 0xF3F9F7)));
  }
  assert(lv_obj_get_y(widgets.q_opt_btns[0]) == lv_obj_get_y(widgets.q_opt_btns[1]));
  assert(lv_obj_get_y(widgets.q_opt_btns[2]) == lv_obj_get_y(widgets.q_opt_btns[3]));
  ClickButton(widgets.q_opt_btns[1]);  // Select option B ("-2")
  assert(!lv_obj_has_state(widgets.q_submit_btn, LV_STATE_DISABLED));
  SaveRawRgb(out_dir, "04_question_selected");

  ClickButton(widgets.q_submit_btn);
  assert(pending_req && pending_req->kind == AsyncOpKind::SubmitAnswer &&
         pending_req->choice == 1);
  WriteResponse q_wr;
  today_snap.revision++;
  today_snap.counts.questions = 13;
  q_wr.summary = today_snap;
  q_wr.result = AnswerResult{
      true, 1, "在数轴上负数位于 $0$ 的左侧，因此 $-2 < 0$。",
      "在数轴上负数位于 0 的左侧，因此 -2 < 0。"};
  assert(session.completeWrite(pending_req->seq, {ErrorKind::None, 200, {}},
                               &q_wr, follow_up));
  do_render();
  assert(lv_obj_get_scroll_bottom(widgets.q_scroll) <= 0);
  SaveRawRgb(out_dir, "05_question_explained");
  assert(CountObjTree(widgets.root, missing_glyphs) == widget_count &&
         missing_glyphs == 0);

  // Also verify long-text 2-option question keeps submit button reachable inside 720x720!
  ClickButton(widgets.q_submit_btn);  // "下一题 >"
  assert(pending_req && pending_req->kind == AsyncOpKind::FetchQuestion);
  LessonResponse q_long;
  assert(DecodeQuestionsResponse(fixtures::kQuestion2OptionsLongText, q_long));
  q_long.summary = today_snap;
  assert(session.completeLesson(pending_req->seq, {ErrorKind::None, 200, {}},
                                &q_long));
  do_render();
  AssertInside720(widgets.q_submit_btn);

  // Back to Today -> Open Daily Check-in
  assert(std::string(lv_label_get_text(widgets.nav_label)) == "返回上页");
  ClickButton(widgets.nav_btn);
  assert(session.completeToday(pending_req->seq, {ErrorKind::None, 200, {}},
                               &today_snap));
  do_render();

  // --- Flow 3: Daily Check-in (offline tasks + math mode dialog) ---
  ClickButton(widgets.checkin_banner);
  assert(session.mode() == ScreenMode::Checkin && pending_req.has_value());
  today_snap.counts.cards = 15;
  today_snap.counts.questions = 20;
  today_snap.completed_core_count = 3;
  today_snap.earned = 50;
  today_snap.available_coins = 50;
  today_snap.counts.offline["chinese"] = {OfflineStatus::Confirmed,
                                          MathCheckinMode::None};
  today_snap.counts.offline["english"] = {OfflineStatus::Pending,
                                          MathCheckinMode::None};
  assert(session.completeToday(pending_req->seq, {ErrorKind::None, 200, {}},
                               &today_snap));
  do_render();
  SaveRawRgb(out_dir, "06_checkin_overview");
  ClickButton(widgets.chk_core_rows[1]);
  assert(session.mode() == ScreenMode::Questions);
  ClickButton(widgets.nav_btn);
  assert(session.mode() == ScreenMode::Checkin);
  assert(session.completeToday(pending_req->seq, {}, &today_snap));
  do_render();

  ClickButton(widgets.chk_offline_rows[3]);
  assert(session.pendingCheckinTaskId() == "paper");
  session.cancelCheckinPrompt();
  do_render();

  // Click offline math row -> opens normal/hard confirmation modal
  ClickButton(widgets.chk_offline_rows[2]);
  assert(session.pendingCheckinTaskId() == "math");
  assert(!lv_obj_has_flag(widgets.chk_dialog, LV_OBJ_FLAG_HIDDEN));
  SaveRawRgb(out_dir, "07_checkin_math_dialog");
  assert(CountObjTree(widgets.root, missing_glyphs) == widget_count &&
         missing_glyphs == 0);

  ClickButton(widgets.chk_confirm_math_hard_btn);
  assert(pending_req && pending_req->kind == AsyncOpKind::SubmitCheckin &&
         pending_req->item_id == "math" &&
         pending_req->math_mode == MathCheckinMode::Hard);
  WriteResponse chk_wr;
  today_snap.revision++;
  today_snap.counts.offline["math"] = {OfflineStatus::Pending,
                                       MathCheckinMode::Hard};
  chk_wr.summary = today_snap;
  assert(session.completeWrite(pending_req->seq, {ErrorKind::None, 200, {}},
                               &chk_wr, follow_up));
  do_render();
  assert(lv_obj_has_flag(widgets.chk_dialog, LV_OBJ_FLAG_HIDDEN));
  assert(lv_obj_has_state(widgets.chk_offline_rows[2], LV_STATE_DISABLED));

  // Exercise real rendering and allocation churn, sampling identical home states.
  constexpr int cycles = 10000;
  const auto start = std::chrono::steady_clock::now();
  std::size_t warm = 0, last = 0, peak = 0;
  LessonResponse complex;
  assert(DecodeQuestionsResponse(fixtures::kQuestion4OptionsComplexFormula, complex));
  for (int i = 0; i <= cycles; ++i) {
    assert(std::string(lv_label_get_text(widgets.nav_label)) == "返回上页");
    ClickButton(widgets.nav_btn);
    assert(session.completeToday(pending_req->seq, {}, &today_snap));
    do_render();
    PumpLvgl();
    lv_mem_monitor_t sample{};
    lv_mem_monitor(&sample);
    last = sample.total_size - sample.free_size;
    if (i == 10) warm = last;
    if (i >= 10 && last > peak) peak = last;
    if (i % 50 == 0) {
      assert(CountObjTree(widgets.root, missing_glyphs) == widget_count);
      assert(lv_mem_test() == LV_RESULT_OK);
    }
    if (i == cycles) break;
    if (i % 2) {
      ClickButton(widgets.cards_tile);
      assert(session.completeLesson(pending_req->seq, {}, &card_lesson));
      do_render();
      ClickButton(widgets.flip_btn);
      session.setAlarmActive(true);
      assert(!session.rateCard(CardRating::Good));
      session.setAlarmActive(false);
      assert(session.cardFlipped());
    } else {
      ClickButton(widgets.questions_tile);
      if (i % 10 == 0) {
        assert(session.completeLesson(pending_req->seq, {ErrorKind::Network, 0, "断网"}, nullptr));
        do_render();
        ClickButton(widgets.status_action_btn);
      }
      const auto& data = i % 4 ? q_long : complex;
      assert(session.completeLesson(pending_req->seq, {}, &data));
      do_render();
      AssertInside720(widgets.q_submit_btn);
      if (data.question->formula_unsupported) assert(!session.chooseOption(0));
    }
    PumpLvgl();
  }
  const double elapsed = std::chrono::duration<double>(
      std::chrono::steady_clock::now() - start).count();
  assert(peak <= warm + 1024 && missing_glyphs == 0);

  // Verify Close button closes PreviewPage::Learning immediately
  ClickButton(widgets.close_btn);
  assert(page_sel.Visible() == PreviewPage::Home);

  // Compute LVGL memory & render latency stats
  lv_mem_monitor_t mon{};
  lv_mem_monitor(&mon);
  double max_render_ms = 0.0, sum_render_ms = 0.0;
  for (double v : render_latencies_ms) {
    sum_render_ms += v;
    if (v > max_render_ms) max_render_ms = v;
  }
  const double avg_render_ms =
      render_latencies_ms.empty()
          ? 0.0
          : sum_render_ms / static_cast<double>(render_latencies_ms.size());

  std::ofstream metrics(out_dir + "/lvgl_metrics.json");
  metrics << "{\n"
          << "  \"resolution\": \"720x720\",\n"
          << "  \"venue\": \"HOST_LVGL_9_5_SIMULATION_NOT_PHYSICAL_DEVICE\",\n"
          << "  \"cycles\": " << cycles << ",\n"
          << "  \"elapsed_s\": " << elapsed << ",\n"
          << "  \"home_heap_warm_peak_end\": [" << warm << ", " << peak << ", " << last << "],\n"
          << "  \"widget_count\": " << widget_count << ",\n"
          << "  \"missing_glyphs\": " << missing_glyphs << ",\n"
          << "  \"session_sizeof_bytes\": " << sizeof(AcceleratorSession) << ",\n"
          << "  \"widgets_sizeof_bytes\": " << sizeof(AcceleratorLvglWidgets) << ",\n"
          << "  \"lvgl_heap_used_bytes\": " << mon.total_size - mon.free_size << ",\n"
          << "  \"lvgl_heap_max_used_bytes\": " << mon.max_used << ",\n"
          << "  \"ui_build_ms\": " << build_ms << ",\n"
          << "  \"ui_render_avg_ms\": " << avg_render_ms << ",\n"
          << "  \"ui_render_max_ms\": " << max_render_ms << "\n"
          << "}\n";
  metrics.close();
  std::printf(
      "PASS 720x720 LVGL harness: widgets=%zu missing_glyphs=%zu "
      "lv_used=%zuB max_used=%zuB build=%.2fms avg_render=%.3fms max_render=%.3fms\n",
      widget_count, missing_glyphs,
      static_cast<std::size_t>(mon.total_size - mon.free_size),
      static_cast<std::size_t>(mon.max_used), build_ms, avg_render_ms,
      max_render_ms);
  return 0;
}
