/**
 * @file ui_map.cpp
 * @brief The Pressure page: an isobar map (left) and the pressure at home (right).
 *
 * The right-hand panel shows the station's pressure now, its 3-hour change,
 * the band a barometer would show (Stormy ... Very dry) and a line of the last
 * 24 hours (station, teal) and next 48 hours (forecast, orange).
 * The map (north-west England: land, sea, coast, isobars every hPa, highs
 * and lows, home, and rain radar on the Now frame) comes ready-made in pixels from GET /api/strip/map and is
 * painted once into a canvas; tapping it steps Now, +12 h, +24 h, +48 h.
 */
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"

#include "ui.h"
#include "ui_common.h"

#define MAP_W MAP_PX_W  ///< Map width in pixels.
#define PANEL_X (MAP_W + 8)

static StripData P;  ///< Last strip data (only the pressure fields are used here).
static lv_obj_t *p_now, *p_band, *p_change, *p_trend;

/** @brief What a barometer dial would say for @p hpa. */
static const char *band(float hpa) {
  if (hpa < 975) return "Stormy";
  if (hpa < 995) return "Rain";
  if (hpa < 1010) return "Change";
  if (hpa < 1025) return "Fair";
  return "Very dry";
}

static lv_obj_t *map_canvas, *map_label, *map_hint, *map_err;
static lv_obj_t *iso_lbl[12], *ctr_lbl[6];
static lv_color_t *map_buf;  ///< MAP_PX_W x MAP_PX_H pixels, in PSRAM.
static const MapData *M;     ///< Frame on show (owned by main.cpp).

#define SEA lv_color_hex(0x12344f)
#define LAND lv_color_hex(0x2f4a30)
#define COAST lv_color_hex(0x8fb08c)
#define ISOBAR lv_color_hex(0xe8edf2)

/** @brief Set one pixel, if it is on the map. */
static inline void px(int x, int y, lv_color_t c) {
  if ((unsigned)x < MAP_PX_W && (unsigned)y < MAP_PX_H) map_buf[y * MAP_PX_W + x] = c;
}

/** @brief Bresenham line; @p thick adds the pixel below for a 2-pixel line. */
static void line(int x0, int y0, int x1, int y1, lv_color_t c, bool thick) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  for (;;) {
    px(x0, y0, c);
    if (thick) px(x0, y0 + 1, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

/** @brief Draw line @p k of the frame (coast or isobar). */
static void polyline(int k, lv_color_t c, bool thick) {
  for (int i = M->lineStart[k] + 1; i < M->lineStart[k + 1]; i++)
    line(M->pts[i - 1][0], M->pts[i - 1][1], M->pts[i][0], M->pts[i][1], c, thick);
}

/** @brief Paint the whole frame into the canvas buffer and place the labels. */
static void paint() {
  for (int i = 0; i < MAP_PX_W * MAP_PX_H; i++) map_buf[i] = SEA;
  for (int k = 0; k < M->nSpans; k++) {
    int y = M->spans[k][0];
    if ((unsigned)y >= MAP_PX_H) continue;
    for (int x = M->spans[k][1]; x <= M->spans[k][2] && x < MAP_PX_W; x++)
      if (x >= 0) map_buf[y * MAP_PX_W + x] = LAND;
  }
  static const lv_color_t RAIN[6] = {SEA, lv_color_hex(0x9aa4ae), lv_color_hex(0x3fd0ff), lv_color_hex(0x2f7dff),
                                     lv_color_hex(0xa040ff), lv_color_hex(0xffd000)};
  for (int k = 0; k < M->nRain; k++) {
    int y = M->rain[k][0], lvl = M->rain[k][3];
    if ((unsigned)y >= MAP_PX_H || lvl < 1 || lvl > 5) continue;
    for (int x = M->rain[k][1]; x <= M->rain[k][2] && x < MAP_PX_W; x++)
      if (x >= 0) map_buf[y * MAP_PX_W + x] = RAIN[lvl];
  }
  for (int k = 0; k < M->nCoast; k++) polyline(k, COAST, false);
  int n_iso = M->nLines - M->nCoast, shown = 0;
  for (int k = 0; k < n_iso; k++) {
    polyline(M->nCoast + k, ISOBAR, true);
    // Label each isobar at the point of it nearest the middle of the map's height.
    if (shown >= 12) continue;
    int best = -1, bd = 1 << 30;
    for (int i = M->lineStart[M->nCoast + k]; i < M->lineStart[M->nCoast + k + 1]; i++) {
      int x = M->pts[i][0], y = M->pts[i][1];
      if (x < 70 || x > MAP_PX_W - 30 || y < 14 || y > MAP_PX_H - 14) continue;  // clear of the edges and the label box
      int d = abs(x - (60 + (k * 97) % (MAP_PX_W - 120)));                    // spread labels across
      if (d < bd) bd = d, best = i;
    }
    if (best < 0) continue;
    char b[8];
    snprintf(b, sizeof b, "%d", M->level[k]);
    lv_label_set_text(iso_lbl[shown], b);
    lv_obj_set_pos(iso_lbl[shown], M->pts[best][0] - 14, M->pts[best][1] - 8);
    lv_obj_clear_flag(iso_lbl[shown], LV_OBJ_FLAG_HIDDEN);
    shown++;
  }
  for (int k = shown; k < 12; k++) lv_obj_add_flag(iso_lbl[k], LV_OBJ_FLAG_HIDDEN);
  for (int k = 0; k < 6; k++) {
    if (k >= M->nCentres) {
      lv_obj_add_flag(ctr_lbl[k], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    char b[8];
    snprintf(b, sizeof b, "%c", M->centres[k].kind);
    lv_label_set_text(ctr_lbl[k], b);
    lv_obj_set_style_text_color(ctr_lbl[k], M->centres[k].kind == 'H' ? lv_color_hex(0x6fb6ff) : lv_color_hex(0xff6b6b), 0);
    lv_obj_set_pos(ctr_lbl[k], M->centres[k].x - 9, M->centres[k].y - 14);
    lv_obj_clear_flag(ctr_lbl[k], LV_OBJ_FLAG_HIDDEN);
  }
  if (M->homeX >= 0) {
    for (int dy = -4; dy <= 4; dy++)
      for (int dx = -4; dx <= 4; dx++) {
        int r2 = dx * dx + dy * dy;
        if (r2 <= 16) px(M->homeX + dx, M->homeY + dy, r2 >= 10 ? lv_color_black() : C_SUN);
      }
  }
}

/** @brief Map tapped: ask for the next frame. */
static void map_tap(lv_event_t *e) {
  if (!M || !M->ok || M->nFrames < 2) return;
  ui_queue(ACT_MAP_FRAME, NAN, (M->frame + 1) % M->nFrames);
  lv_label_set_text(map_hint, "Loading...");
}

void ui_map(const MapData *m) {
  M = m;
  if (!map_buf || !m || !m->ok) return;
  paint();
  char b[64];
  snprintf(b, sizeof b, "%s%s%s", m->label, m->radar[0] ? "  " : "", m->radar);
  lv_label_set_text(map_label, b);
  lv_label_set_text(map_hint, m->nFrames > 1 ? "Tap for later" : "");
  lv_label_set_text(map_err, m->error);
  lv_obj_invalidate(map_canvas);
}

/** @brief Draw callback: pressure for the last 24 h (teal) and next 48 h (orange). */
static void trend_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  if (!P.hasPressure || P.nPast + P.nNext < 2) return;
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  int w = lv_area_get_width(&a), top = a.y1 + 4, bottom = a.y2 - 14;
  float lo = 1e9, hi = -1e9;
  for (int k = 0; k < P.nPast; k++) lo = fminf(lo, P.pPast[k]), hi = fmaxf(hi, P.pPast[k]);
  for (int k = 0; k < P.nNext; k++) lo = fminf(lo, P.pNext[k]), hi = fmaxf(hi, P.pNext[k]);
  if (hi - lo < 8) {
    float m = (hi + lo) / 2;
    lo = m - 4;
    hi = m + 4;
  }
  // 24 hours back + 48 ahead across the width; "now" is a third of the way in.
  const int span = 72;
  int nowx = a.x1 + w * 24 / span;
  ui_line(ctx, nowx, top, nowx, bottom, 1, C_LINE);
  auto px = [&](int hour_from_now) { return a.x1 + w * (24 + hour_from_now) / span; };
  auto py = [&](float v) { return bottom - (int)((v - lo) / (hi - lo) * (bottom - top)); };
  for (int k = 1; k < P.nPast; k++) {
    int h0 = k - P.nPast, h1 = k + 1 - P.nPast;
    ui_line(ctx, px(h0), py(P.pPast[k - 1]), px(h1), py(P.pPast[k]), 2, C_WIND);
  }
  for (int k = 1; k < P.nNext; k++) ui_line(ctx, px(k), py(P.pNext[k - 1]), px(k + 1), py(P.pNext[k]), 2, C_WARM);
  char b[8];
  snprintf(b, sizeof b, "%.0f", hi);
  ui_text(ctx, a.x2 - 16, top - 2, b, &lv_font_montserrat_12, C_DIM);
  snprintf(b, sizeof b, "%.0f", lo);
  ui_text(ctx, a.x2 - 16, bottom - 14, b, &lv_font_montserrat_12, C_DIM);
  ui_text(ctx, a.x1 + 12, bottom + 1, "-24h", &lv_font_montserrat_12, C_DIM);
  ui_text(ctx, nowx, bottom + 1, "now", &lv_font_montserrat_12, C_DIM);
  ui_text(ctx, a.x2 - 18, bottom + 1, "+48h", &lv_font_montserrat_12, C_DIM);
}

void ui_build_map(lv_obj_t *p) {
  map_buf = (lv_color_t *)heap_caps_malloc(MAP_PX_W * MAP_PX_H * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  map_canvas = lv_canvas_create(p);
  lv_obj_set_pos(map_canvas, 0, 0);
  if (map_buf) {
    for (int i = 0; i < MAP_PX_W * MAP_PX_H; i++) map_buf[i] = SEA;
    lv_canvas_set_buffer(map_canvas, map_buf, MAP_PX_W, MAP_PX_H, LV_IMG_CF_TRUE_COLOR);
  }
  lv_obj_add_flag(map_canvas, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(map_canvas, map_tap, LV_EVENT_SHORT_CLICKED, NULL);
  for (int k = 0; k < 12; k++) {
    iso_lbl[k] = ui_label(p, &lv_font_montserrat_12, C_TEXT, 0, 0, "");
    lv_obj_set_style_bg_color(iso_lbl[k], SEA, 0);
    lv_obj_set_style_bg_opa(iso_lbl[k], LV_OPA_60, 0);
    lv_obj_add_flag(iso_lbl[k], LV_OBJ_FLAG_HIDDEN);
  }
  for (int k = 0; k < 6; k++) {
    ctr_lbl[k] = ui_label(p, &lv_font_montserrat_24, C_TEXT, 0, 0, "");
    lv_obj_add_flag(ctr_lbl[k], LV_OBJ_FLAG_HIDDEN);
  }
  map_label = ui_label(p, &lv_font_montserrat_14, C_TEXT, 4, 2, "Isobars: waiting...");
  lv_obj_set_style_bg_color(map_label, C_BG, 0);
  lv_obj_set_style_bg_opa(map_label, LV_OPA_70, 0);
  lv_obj_set_style_pad_hor(map_label, 4, 0);
  map_hint = ui_label(p, &lv_font_montserrat_12, C_DIM, 4, 154, "");
  lv_obj_set_style_bg_color(map_hint, C_BG, 0);
  lv_obj_set_style_bg_opa(map_hint, LV_OPA_70, 0);
  map_err = ui_label(p, &lv_font_montserrat_12, C_WATCH, 4, 136, "");
  ui_label(p, &lv_font_montserrat_12, C_DIM, PANEL_X, 4, "PRESSURE AT HOME");
  p_now = ui_label(p, &lv_font_montserrat_28, C_TEXT, PANEL_X, 18, "--");
  p_band = ui_label(p, &lv_font_montserrat_16, C_WATCH, PANEL_X + 130, 26, "");
  p_change = ui_label(p, &lv_font_montserrat_14, C_DIM, PANEL_X, 52, "");
  p_trend = ui_canvas(p, PANEL_X, 74, 640 - PANEL_X - 4, 96, trend_draw);
}

void ui_map_update(const StripData &d) {
  P = d;
  char b[48];
  if (!d.hasPressure) {
    lv_label_set_text(p_now, "--");
    lv_label_set_text(p_band, "");
    lv_label_set_text(p_change, "");
  } else {
    snprintf(b, sizeof b, "%.0f hPa", d.pNow);
    lv_label_set_text(p_now, b);
    lv_label_set_text(p_band, band(d.pNow));
    const char *arrow = d.pChange3h > 0.5f ? LV_SYMBOL_UP " " : d.pChange3h < -0.5f ? LV_SYMBOL_DOWN " " : "";
    snprintf(b, sizeof b, "%s%+.1f in 3 hours", arrow, d.pChange3h);
    lv_label_set_text(p_change, b);
  }
  lv_obj_invalidate(p_trend);
}
