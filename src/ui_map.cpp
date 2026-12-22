/**
 * @file ui_map.cpp
 * @brief The Pressure page: an isobar map (left) and the pressure at home (right).
 *
 * The right-hand panel shows the station's pressure now, its 3-hour change,
 * the band a barometer would show (Stormy ... Very dry) and a line of the last
 * 24 hours (station, teal) and next 48 hours (forecast, orange).
 * The map (north-west England: land, sea, coast, isobars every hPa, highs
 * and lows, home, and rain radar on the Now frame) comes ready-made in pixels from GET /api/strip/map and is
 * painted into a canvas. While the page is on screen it plays the forecast:
 * now (with radar) for 4 s, then every half hour to +48 h (0.4 s each) with estimated
 * fronts (cold blue triangles, warm red half discs). Tap to pause.
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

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

static lv_obj_t *map_canvas, *map_label, *map_hint, *map_err, *map_page;
static lv_obj_t *iso_lbl[12], *ctr_lbl[6];
static lv_color_t *map_buf;   ///< MAP_PX_W x MAP_PX_H pixels, in PSRAM.
static const MapData *M;      ///< Fixed layers and now (owned by main.cpp).
static const MapAnim *A;      ///< Forecast to play (owned by main.cpp), or NULL.
static int frame;             ///< Frame on show (0 = now, with radar).
static bool paused;           ///< Tapped to hold the current frame.
static uint32_t next_step_ms; ///< When to move to the next frame.
static bool on_screen;        ///< The map page was on screen at the last timer tick.
static bool played_once;      ///< A whole loop has played since the page came on screen.

#define SEA lv_color_hex(0x12344f)
#define LAND lv_color_hex(0x2f4a30)
#define COAST lv_color_hex(0x8fb08c)
#define ISOBAR lv_color_hex(0xe8edf2)
#define F_COLD lv_color_hex(0x3d7bff)
#define F_WARM lv_color_hex(0xff4d4d)
#define F_STAT lv_color_hex(0xc060ff)

#define HOLD_NOW_MS 4000   ///< Now (with radar) stays this long.
#define STEP_MS 400        ///< Each forecast frame (half an hour): 48 hours play in about 40 s.
#define HOLD_END_MS 2500   ///< The last frame stays this long.

/** @brief Set one pixel, if it is on the map. */
static inline void px(int x, int y, lv_color_t c) {
  if ((unsigned)x < MAP_PX_W && (unsigned)y < MAP_PX_H) map_buf[y * MAP_PX_W + x] = c;
}

/** @brief Bresenham line, @p w pixels wide (1-3). */
static void line(int x0, int y0, int x1, int y1, lv_color_t c, int w) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
  bool steep = -dy > dx;
  for (;;) {
    px(x0, y0, c);
    if (w >= 2) steep ? px(x0 + 1, y0, c) : px(x0, y0 + 1, c);
    if (w >= 3) steep ? px(x0 - 1, y0, c) : px(x0, y0 - 1, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

/** @brief Draw points @p a .. @p b - 1 of @p pts as one line. */
static void polyline(const int16_t (*pts)[2], int a, int b, lv_color_t c, int w) {
  for (int i = a + 1; i < b; i++) line(pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1], c, w);
}

/** @brief Fill a triangle (front symbol). */
static void tri(float ax, float ay, float bx, float by, float cx, float cy, lv_color_t c) {
  int x0 = floorf(fminf(ax, fminf(bx, cx))), x1 = ceilf(fmaxf(ax, fmaxf(bx, cx)));
  int y0 = floorf(fminf(ay, fminf(by, cy))), y1 = ceilf(fmaxf(ay, fmaxf(by, cy)));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float d1 = (x - bx) * (ay - by) - (ax - bx) * (y - by);
      float d2 = (x - cx) * (by - cy) - (bx - cx) * (y - cy);
      float d3 = (x - ax) * (cy - ay) - (cx - ax) * (y - ay);
      bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
      if (!(neg && pos)) px(x, y, c);
    }
}

/** @brief Fill half a disc on the @p nx, @p ny side (warm front symbol). */
static void half_disc(float cx, float cy, float r, float nx, float ny, lv_color_t c) {
  for (int y = (int)(cy - r); y <= (int)(cy + r); y++)
    for (int x = (int)(cx - r); x <= (int)(cx + r); x++) {
      float dx = x - cx, dy = y - cy;
      if (dx * dx + dy * dy <= r * r && dx * nx + dy * ny >= 0) px(x, y, c);
    }
}

/** @brief A front: a thick line with triangles (cold), half discs (warm) or both (stationary). */
static void front(const MapOverlay &o, int k) {
  FrontKind kind = o.fKind[k];
  lv_color_t c = kind == FRONT_COLD ? F_COLD : kind == FRONT_WARM ? F_WARM : F_STAT;
  int a = o.fStart[k], b = o.fStart[k + 1];
  polyline(o.fPts, a, b, c, 3);
  float carry = 10, side = o.fSide[k];
  int n = 0;
  for (int i = a + 1; i < b; i++) {
    float x0 = o.fPts[i - 1][0], y0 = o.fPts[i - 1][1], dx = o.fPts[i][0] - x0, dy = o.fPts[i][1] - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) continue;
    float ux = dx / len, uy = dy / len, nx = -uy * side, ny = ux * side;
    for (float t = carry; t < len; t += 22) {
      float x = x0 + ux * t, y = y0 + uy * t;
      bool cold = kind == FRONT_COLD || (kind == FRONT_STATIONARY && n % 2 == 0);
      lv_color_t sc = kind == FRONT_STATIONARY ? (cold ? F_COLD : F_WARM) : c;
      // Stationary fronts put the two kinds on opposite sides.
      float sx = kind == FRONT_STATIONARY && !cold ? -nx : nx, sy = kind == FRONT_STATIONARY && !cold ? -ny : ny;
      if (cold) tri(x - ux * 5, y - uy * 5, x + ux * 5, y + uy * 5, x + sx * 7, y + sy * 7, sc);
      else half_disc(x, y, 5, sx, sy, sc);
      n++;
      carry = t + 22 - len;
    }
    if (carry >= len) carry -= len;
  }
}

/** @brief Paint land, sea, coast (and radar on frame 0), then overlay @p o, and place the labels. */
static void paint(const MapOverlay &o, bool radar) {
  for (int i = 0; i < MAP_PX_W * MAP_PX_H; i++) map_buf[i] = SEA;
  for (int k = 0; k < M->nSpans; k++) {
    int y = M->spans[k][0];
    if ((unsigned)y >= MAP_PX_H) continue;
    for (int x = M->spans[k][1]; x <= M->spans[k][2] && x < MAP_PX_W; x++)
      if (x >= 0) map_buf[y * MAP_PX_W + x] = LAND;
  }
  static const lv_color_t RAIN[6] = {SEA, lv_color_hex(0x9aa4ae), lv_color_hex(0x3fd0ff), lv_color_hex(0x2f7dff),
                                     lv_color_hex(0xa040ff), lv_color_hex(0xffd000)};
  for (int k = 0; radar && k < M->nRain; k++) {
    int y = M->rain[k][0], lvl = M->rain[k][3];
    if ((unsigned)y >= MAP_PX_H || lvl < 1 || lvl > 5) continue;
    for (int x = M->rain[k][1]; x <= M->rain[k][2] && x < MAP_PX_W; x++)
      if (x >= 0) map_buf[y * MAP_PX_W + x] = RAIN[lvl];
  }
  for (int k = 0; k < M->nCoast; k++) polyline(M->coastPts, M->coastStart[k], M->coastStart[k + 1], COAST, 1);
  int shown = 0;
  for (int k = 0; k < o.nIso; k++) {
    polyline(o.isoPts, o.isoStart[k], o.isoStart[k + 1], ISOBAR, 2);
    // Label each isobar somewhere along it, spread across the map.
    if (shown >= 12) continue;
    int best = -1, bd = 1 << 30;
    for (int i = o.isoStart[k]; i < o.isoStart[k + 1]; i++) {
      int x = o.isoPts[i][0], y = o.isoPts[i][1];
      if (x < 70 || x > MAP_PX_W - 30 || y < 14 || y > MAP_PX_H - 14) continue;  // clear of the edges and the label box
      int d = abs(x - (60 + (k * 97) % (MAP_PX_W - 120)));
      if (d < bd) bd = d, best = i;
    }
    if (best < 0) continue;
    char b[8];
    snprintf(b, sizeof b, "%d", o.level[k]);
    lv_label_set_text(iso_lbl[shown], b);
    lv_obj_set_pos(iso_lbl[shown], o.isoPts[best][0] - 14, o.isoPts[best][1] - 8);
    lv_obj_clear_flag(iso_lbl[shown], LV_OBJ_FLAG_HIDDEN);
    shown++;
  }
  for (int k = shown; k < 12; k++) lv_obj_add_flag(iso_lbl[k], LV_OBJ_FLAG_HIDDEN);
  for (int k = 0; k < o.nFronts; k++) front(o, k);
  for (int k = 0; k < 6; k++) {
    if (k >= o.nCentres) {
      lv_obj_add_flag(ctr_lbl[k], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    char b[4] = {o.centres[k].kind, 0};
    lv_label_set_text(ctr_lbl[k], b);
    lv_obj_set_style_text_color(ctr_lbl[k], o.centres[k].kind == 'H' ? lv_color_hex(0x6fb6ff) : lv_color_hex(0xff6b6b), 0);
    lv_obj_set_pos(ctr_lbl[k], o.centres[k].x - 9, o.centres[k].y - 14);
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

/** @brief A timeline along the bottom of the map: how far into the 48 hours this frame is. */
static void timeline() {
  if (!A || A->n < 2) return;
  const int y0 = MAP_PX_H - 4, x0 = 0, w = MAP_PX_W;
  int fill = w * frame / (A->n - 1);
  for (int y = y0; y < MAP_PX_H; y++)
    for (int x = x0; x < w; x++) map_buf[y * MAP_PX_W + x] = x < fill ? C_WARM : lv_color_hex(0x1c2733);
  for (int k = 1; k < 2; k++) {  // a tick at +24 h
    int x = w * k / 2;
    for (int y = y0 - 3; y < MAP_PX_H; y++) px(x, y, C_TEXT);
  }
}

/** @brief Show the current frame: now with radar, or a forecast frame, with its time. */
static void show_frame() {
  if (!map_buf || !M || !M->ok) return;
  bool now = frame == 0 || !A || frame >= A->n;
  const MapOverlay &o = now ? M->now : A->f[frame];
  paint(o, now);
  timeline();
  char b[64];
  if (now) {
    char hhmm[8] = "";
    time_t t = time(nullptr);
    struct tm lt;
    if (t > 1600000000) strftime(hhmm, sizeof hhmm, "%H:%M", localtime_r(&t, &lt));
    snprintf(b, sizeof b, "Now %s%s%s", hhmm, M->radar[0] ? "   " : "", M->radar);
  } else {
    snprintf(b, sizeof b, "%s   +%dh", o.label, o.minutes / 60);
  }
  lv_label_set_text(map_label, b);
  lv_label_set_text(map_hint, !A || A->n < 2 ? "" : paused ? "Paused: tap to play" : "Tap to pause");
  lv_label_set_text(map_err, M->error);
  lv_obj_invalidate(map_canvas);
}

/** @brief Timer: step through the forecast while the map page is on screen. */
static void step(lv_timer_t *t) {
  bool visible = lv_scr_act() == map_page;
  uint32_t now = lv_tick_get();
  if (visible && !on_screen) {  // just swiped (or moved) to the map: start from now
    frame = 0;
    played_once = false;
    paused = false;
    next_step_ms = now + HOLD_NOW_MS;
    show_frame();
  }
  on_screen = visible;
  if (!visible || paused || !A || A->n < 2) return;
  if ((int32_t)(now - next_step_ms) < 0) return;
  frame = (frame + 1) % A->n;
  if (frame == 0) played_once = true;
  next_step_ms = now + (frame == 0 ? HOLD_NOW_MS : frame == A->n - 1 ? HOLD_END_MS : STEP_MS);
  show_frame();
}

/** @brief Map tapped: pause or play. */
static void map_tap(lv_event_t *e) {
  paused = !paused;
  next_step_ms = lv_tick_get() + STEP_MS;
  show_frame();
}

bool ui_map_playing() { return on_screen && !paused && A && A->n > 1 && !played_once; }

void ui_map(const MapData *m) {
  M = m;
  if (frame == 0 || !A) show_frame();
}

void ui_map_anim(const MapAnim *a) {
  A = a;
  if (!A || frame >= A->n) frame = 0;
  show_frame();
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
  map_page = p;
  lv_timer_create(step, 100, NULL);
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
  map_label = ui_label(p, &lv_font_montserrat_20, C_TEXT, 4, 2, "Isobars: waiting...");
  lv_obj_set_style_bg_color(map_label, C_BG, 0);
  lv_obj_set_style_bg_opa(map_label, LV_OPA_70, 0);
  lv_obj_set_style_pad_hor(map_label, 4, 0);
  map_hint = ui_label(p, &lv_font_montserrat_12, C_DIM, 4, 150, "");
  lv_obj_set_style_bg_color(map_hint, C_BG, 0);
  lv_obj_set_style_bg_opa(map_hint, LV_OPA_70, 0);
  map_err = ui_label(p, &lv_font_montserrat_12, C_WATCH, 4, 132, "");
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
