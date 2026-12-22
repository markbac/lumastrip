/**
 * @file ui.cpp
 * @brief Page loop, status box, messages, shared helpers, and the Now and
 *        Forecast pages (see ui.h).
 *
 * Weather pictures, the wind compass and the 12-hour chart are drawn with
 * LVGL draw calls in LV_EVENT_DRAW_MAIN callbacks rather than images, so they
 * scale to any size and need no image files. The callbacks read the static
 * copy D of the last data.
 */
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "ui_common.h"

static StripData D;  ///< Last data shown; the draw callbacks read it.
static bool night;   ///< After sunset: "clear" on the Now page is a moon.

/// @name Page loop
/// @{
#define MAX_PAGES 6
static lv_obj_t *pages[MAX_PAGES];  ///< Each page is an LVGL screen.
static int n_pages;                 ///< Pages made so far.
static int cur_page;                ///< Index of the page on show.
static uint32_t anim_until;         ///< lv_tick time the slide ends; swipes before then are ignored.
/// @}

static lv_obj_t *status_box, *status_lbl;  ///< Full-screen message (top layer).
static lv_obj_t *toast;                    ///< Short message after a button press (top layer).
static lv_timer_t *toast_timer;            ///< Hides the toast.
static UiAction pending = {ACT_NONE, NAN, 0};  ///< Button press waiting for main.cpp.
// Now screen
static lv_obj_t *now_icon, *now_text, *now_clock, *now_temp, *now_feels, *now_hilo, *now_rain, *now_sun;
static lv_obj_t *cap_rh, *val_rh, *cap_pres, *val_pres, *cap_gust, *val_gust;
static lv_obj_t *compass, *cmp_from, *cmp_speed, *cmp_unit, *cmp_gust;
// Forecast screen
static lv_obj_t *fc_note, *fc_clock, *fc_chart;
static lv_obj_t *day_name[4], *day_icon[4], *day_temp[4], *day_rain[4], *day_gust[4];

// ---------------------------------------------------------------- drawing helpers

/** @brief Filled circle centred on (cx, cy). */
void ui_dot(lv_draw_ctx_t *ctx, int cx, int cy, int r, lv_color_t c) {
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.radius = LV_RADIUS_CIRCLE;
  d.bg_color = c;
  d.bg_opa = LV_OPA_COVER;
  lv_area_t a = {(lv_coord_t)(cx - r), (lv_coord_t)(cy - r), (lv_coord_t)(cx + r), (lv_coord_t)(cy + r)};
  lv_draw_rect(ctx, &d, &a);
}

/** @brief Filled (optionally rounded, see-through) rectangle. */
void ui_box(lv_draw_ctx_t *ctx, int x1, int y1, int x2, int y2, int radius, lv_color_t c, lv_opa_t opa) {
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.radius = radius;
  d.bg_color = c;
  d.bg_opa = opa;
  lv_area_t a = {(lv_coord_t)x1, (lv_coord_t)y1, (lv_coord_t)x2, (lv_coord_t)y2};
  lv_draw_rect(ctx, &d, &a);
}

/** @brief Line with round ends. */
void ui_line(lv_draw_ctx_t *ctx, int x1, int y1, int x2, int y2, int w, lv_color_t c, lv_opa_t opa) {
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.color = c;
  d.width = w;
  d.round_start = d.round_end = 1;
  d.opa = opa;
  lv_point_t a = {(lv_coord_t)x1, (lv_coord_t)y1}, b = {(lv_coord_t)x2, (lv_coord_t)y2};
  lv_draw_line(ctx, &d, &a, &b);
}

/** @brief Text centred on @p cx, top at @p y (at most 60 px wide). */
void ui_text(lv_draw_ctx_t *ctx, int cx, int y, const char *s, const lv_font_t *f, lv_color_t c) {
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.font = f;
  d.color = c;
  d.align = LV_TEXT_ALIGN_CENTER;
  lv_area_t a = {(lv_coord_t)(cx - 30), (lv_coord_t)y, (lv_coord_t)(cx + 30), (lv_coord_t)(y + f->line_height)};
  lv_draw_label(ctx, &d, &a, s, NULL);
}

/** @brief Cloud of three puffs on a rounded base; @p s is the picture size. */
static void cloud(lv_draw_ctx_t *ctx, int cx, int cy, int s, lv_color_t c) {
  ui_box(ctx, cx - s * 38 / 100, cy, cx + s * 38 / 100, cy + s * 20 / 100, s * 10 / 100, c);
  ui_dot(ctx, cx - s * 18 / 100, cy + s * 2 / 100, s * 17 / 100, c);
  ui_dot(ctx, cx + s * 4 / 100, cy - s * 6 / 100, s * 23 / 100, c);
  ui_dot(ctx, cx + s * 24 / 100, cy + s * 5 / 100, s * 14 / 100, c);
}

/** @brief Sun of radius @p r with eight rays. */
static void sun(lv_draw_ctx_t *ctx, int cx, int cy, int r) {
  for (int k = 0; k < 8; k++) {
    float a = k * 3.14159f / 4;
    ui_line(ctx, cx + cosf(a) * r * 1.45f, cy + sinf(a) * r * 1.45f, cx + cosf(a) * r * 1.9f, cy + sinf(a) * r * 1.9f,
         r / 5 + 1, C_SUN);
  }
  ui_dot(ctx, cx, cy, r, C_SUN);
}

/** @brief Crescent: a disc with a background-coloured disc over one side. */
static void moon(lv_draw_ctx_t *ctx, int cx, int cy, int r) {
  ui_dot(ctx, cx, cy, r, C_MOON);
  ui_dot(ctx, cx + r * 45 / 100, cy - r * 30 / 100, r * 85 / 100, C_BG);
}

/**
 * @brief Draw callback for a weather picture.
 *
 * The picture name (clear, partly, cloud, drizzle, rain, snow, storm) is the
 * object's user data, set by set_icon().
 */
static void icon_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  const char *kind = (const char *)lv_obj_get_user_data(obj);
  if (!kind || !*kind) return;
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  int w = lv_area_get_width(&a), h = lv_area_get_height(&a);
  int s = w < h * 5 / 4 ? w : h * 5 / 4;
  int cx = a.x1 + w / 2, cy = a.y1 + h / 2;
  bool dark = night && obj == now_icon;  // only the Now picture shows the moon; forecasts are daytime

  if (!strcmp(kind, "clear")) {
    if (dark) moon(ctx, cx, cy, s * 28 / 100);
    else sun(ctx, cx, cy, s * 22 / 100);
  } else if (!strcmp(kind, "partly")) {
    if (dark) moon(ctx, cx - s * 14 / 100, cy - s * 12 / 100, s * 20 / 100);
    else sun(ctx, cx - s * 14 / 100, cy - s * 14 / 100, s * 15 / 100);
    cloud(ctx, cx + s * 6 / 100, cy + s * 6 / 100, s * 85 / 100, C_CLOUD);
  } else if (!strcmp(kind, "cloud")) {
    cloud(ctx, cx, cy, s, C_CLOUD);
  } else {
    // Something falls out of the cloud.
    bool storm = !strcmp(kind, "storm");
    int top = cy - s * 14 / 100;
    cloud(ctx, cx, top, s, storm ? C_STORM : C_CLOUD);
    int y0 = top + s * 26 / 100, y1 = cy + s * 42 / 100;
    if (storm) {
      lv_point_t p[6] = {{(lv_coord_t)(cx + s * 4 / 100), (lv_coord_t)y0}, {(lv_coord_t)(cx - s * 10 / 100), (lv_coord_t)(y0 + s * 16 / 100)},
                         {(lv_coord_t)(cx), (lv_coord_t)(y0 + s * 16 / 100)}, {(lv_coord_t)(cx - s * 8 / 100), (lv_coord_t)(y1 + s * 4 / 100)},
                         {(lv_coord_t)(cx + s * 12 / 100), (lv_coord_t)(y0 + s * 10 / 100)}, {(lv_coord_t)(cx + s * 2 / 100), (lv_coord_t)(y0 + s * 10 / 100)}};
      lv_draw_rect_dsc_t d;
      lv_draw_rect_dsc_init(&d);
      d.bg_color = C_SUN;
      d.bg_opa = LV_OPA_COVER;
      lv_draw_polygon(ctx, &d, p, 6);
    } else if (!strcmp(kind, "snow")) {
      for (int k = -1; k <= 1; k++) {
        ui_dot(ctx, cx + k * s * 18 / 100, y0 + s * 8 / 100 + (k & 1) * s * 10 / 100, s / 22 + 1, C_TEXT);
      }
    } else {
      bool drizzle = !strcmp(kind, "drizzle");
      int len = drizzle ? s * 7 / 100 : (y1 - y0);
      for (int k = -1; k <= 1; k++) {
        int x = cx + k * s * 18 / 100, yy = y0 + (k & 1) * s * 6 / 100;
        ui_line(ctx, x, yy, x - len / 3, yy + len, s / 18 + 1, C_RAIN);
      }
    }
  }
}

/** @brief Make an empty picture object of the given size. */
static lv_obj_t *make_icon(lv_obj_t *parent, int w, int h) { return ui_canvas(parent, 0, 0, w, h, icon_draw); }

/** @brief Choose the picture shown by an object from make_icon(). */
static void set_icon(lv_obj_t *o, const char *kind) {
  lv_obj_set_user_data(o, (void *)kind);
  lv_obj_invalidate(o);
}

/**
 * @brief Draw callback for the wind compass: ring, 16 ticks, N/E/S/W, and an
 *        arrow on the rim at the direction the wind comes FROM, pointing inwards.
 */
static void compass_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  int cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2;
  int R = (lv_area_get_height(&a)) / 2 - 16;

  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.color = C_DIM;
  arc.width = 3;
  lv_point_t c = {(lv_coord_t)cx, (lv_coord_t)cy};
  lv_draw_arc(ctx, &arc, &c, R, 0, 360);
  for (int k = 0; k < 16; k++) {
    float ang = k * 22.5f * 3.14159f / 180;
    int in = (k % 4 == 0) ? R - 12 : R - 6;
    ui_line(ctx, cx + sinf(ang) * in, cy - cosf(ang) * in, cx + sinf(ang) * R, cy - cosf(ang) * R, 2, C_DIM);
  }
  const char *L[4] = {"N", "E", "S", "W"};
  for (int k = 0; k < 4; k++) {
    float ang = k * 90 * 3.14159f / 180;
    int r = R + 9;
    ui_text(ctx, cx + sinf(ang) * r, cy - cosf(ang) * r - 7, L[k], &lv_font_montserrat_12, k == 0 ? C_TEXT : C_DIM);
  }
  if (!D.hasNow) return;
  float th = D.dir * 3.14159f / 180;
  float sx = sinf(th), cy_ = cosf(th);
  int tipx = cx + sx * (R - 18), tipy = cy - cy_ * (R - 18);
  int bx = cx + sx * (R + 4), by = cy - cy_ * (R + 4);
  int px = cy_ * 9, py = sx * 9;
  lv_point_t p[3] = {{(lv_coord_t)tipx, (lv_coord_t)tipy}, {(lv_coord_t)(bx + px), (lv_coord_t)(by + py)}, {(lv_coord_t)(bx - px), (lv_coord_t)(by - py)}};
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_color = C_WIND;
  d.bg_opa = LV_OPA_COVER;
  lv_draw_polygon(ctx, &d, p, 3);
}

/** @brief false for a missing value (NAN). */
static bool num_ok(float v) { return !isnan(v); }

/** @brief "7°", or "--" when missing. */
static void fmt_temp(char *buf, size_t n, float v) {
  if (!num_ok(v)) snprintf(buf, n, "--");
  else snprintf(buf, n, "%.0f°", v);
}

/**
 * @brief Draw callback for the 12-hour chart.
 *
 * Night hours get a slightly lighter column; rain is a blue bar scaled to the
 * wettest hour (at least 2 mm) and more solid the likelier it is; temperature
 * is an orange line, labelled every second hour.
 */
static void chart_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  if (D.nh < 2) return;
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  int w = lv_area_get_width(&a), h = lv_area_get_height(&a);
  int top = a.y1 + 18, bottom = a.y2 - 18;
  float colw = (float)w / D.nh;

  float tmin = 1e9, tmax = -1e9, rmax = 2.0f;
  for (int k = 0; k < D.nh; k++) {
    if (num_ok(D.hours[k].t)) {
      tmin = fminf(tmin, D.hours[k].t);
      tmax = fmaxf(tmax, D.hours[k].t);
    }
    rmax = fmaxf(rmax, D.hours[k].r);
  }
  if (tmax - tmin < 4) {
    float mid = (tmax + tmin) / 2;
    tmin = mid - 2;
    tmax = mid + 2;
  }

  // Night hours a shade lighter than the background so the evening shows.
  for (int k = 0; k < D.nh; k++) {
    int x1 = a.x1 + k * colw, x2 = a.x1 + (k + 1) * colw - 1;
    if (!D.hours[k].day) ui_box(ctx, x1, a.y1 + 16, x2, bottom, 0, lv_color_hex(0x0d131b));
    if (D.hours[k].r > 0.05f) {
      int bh = (int)((D.hours[k].r / rmax) * (bottom - top) * 0.7f) + 2;
      lv_opa_t opa = (lv_opa_t)(110 + D.hours[k].p * 145 / 100);
      ui_box(ctx, x1 + 3, bottom - bh, x2 - 3, bottom, 2, C_RAIN, opa);
    }
  }
  ui_line(ctx, a.x1, bottom, a.x2, bottom, 1, C_LINE);

  lv_point_t prev = {0, 0};
  for (int k = 0; k < D.nh; k++) {
    if (!num_ok(D.hours[k].t)) continue;
    int x = a.x1 + k * colw + colw / 2;
    int y = bottom - 10 - (int)((D.hours[k].t - tmin) / (tmax - tmin) * (bottom - top - 24));
    if (k > 0) ui_line(ctx, prev.x, prev.y, x, y, 3, C_WARM);
    prev.x = x;
    prev.y = y;
  }
  char buf[8];
  for (int k = 0; k < D.nh; k += 2) {
    int x = a.x1 + k * colw + colw / 2;
    if (num_ok(D.hours[k].t)) {
      int y = bottom - 10 - (int)((D.hours[k].t - tmin) / (tmax - tmin) * (bottom - top - 24));
      ui_dot(ctx, x, y, 3, C_WARM);
      fmt_temp(buf, sizeof buf, D.hours[k].t);
      ui_text(ctx, x, y - 19, buf, &lv_font_montserrat_12, C_TEXT);
    }
    ui_text(ctx, x, bottom + 3, D.hours[k].h, &lv_font_montserrat_12, C_DIM);
  }
  (void)h;
}

// ---------------------------------------------------------------- building

/** @brief Make a label with font, colour and position. */
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, int x, int y, const char *s) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, c, 0);
  lv_obj_set_pos(l, x, y);
  lv_label_set_text(l, s);
  return l;
}

/** @brief Make a label @p w wide with its text centred. */
lv_obj_t *ui_centered(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, int x, int y, int w) {
  lv_obj_t *l = ui_label(parent, f, c, x, y);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}

/** @brief Lay out the Now page: picture+clock | temperatures | details | compass. */
static void build_now(lv_obj_t *t) {
  now_icon = make_icon(t, 110, 84);
  lv_obj_set_pos(now_icon, 6, 6);
  now_text = ui_centered(t, &lv_font_montserrat_14, C_DIM, 0, 94, 122);
  lv_label_set_long_mode(now_text, LV_LABEL_LONG_DOT);
  now_clock = ui_centered(t, &lv_font_montserrat_28, C_TEXT, 0, 124, 122);

  now_temp = ui_label(t, &lv_font_montserrat_48, C_TEXT, 132, 2, "--");
  now_feels = ui_label(t, &lv_font_montserrat_16, C_DIM, 136, 58);
  now_hilo = ui_label(t, &lv_font_montserrat_16, C_TEXT, 136, 82);
  lv_label_set_recolor(now_hilo, true);
  now_rain = ui_label(t, &lv_font_montserrat_16, C_RAIN, 136, 108);
  now_sun = ui_label(t, &lv_font_montserrat_14, C_DIM, 136, 136);

  int x = 336;
  cap_rh = ui_label(t, &lv_font_montserrat_12, C_DIM, x, 8, "HUMIDITY");
  val_rh = ui_label(t, &lv_font_montserrat_24, C_TEXT, x, 22);
  cap_pres = ui_label(t, &lv_font_montserrat_12, C_DIM, x, 60, "PRESSURE hPa");
  val_pres = ui_label(t, &lv_font_montserrat_24, C_TEXT, x, 74);
  cap_gust = ui_label(t, &lv_font_montserrat_12, C_DIM, x, 112, "TOP GUST TODAY");
  val_gust = ui_label(t, &lv_font_montserrat_24, C_WIND, x, 126);

  compass = lv_obj_create(t);
  lv_obj_remove_style_all(compass);
  lv_obj_set_size(compass, 168, 168);
  lv_obj_set_pos(compass, 470, 2);
  lv_obj_clear_flag(compass, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(compass, compass_draw, LV_EVENT_DRAW_MAIN, NULL);
  cmp_from = ui_centered(compass, &lv_font_montserrat_14, C_DIM, 34, 44, 100);
  cmp_speed = ui_centered(compass, &lv_font_montserrat_28, C_TEXT, 34, 62, 100);
  cmp_unit = ui_centered(compass, &lv_font_montserrat_12, C_DIM, 34, 94, 100);
  cmp_gust = ui_centered(compass, &lv_font_montserrat_12, C_WIND, 34, 110, 100);
}

/** @brief Lay out the Forecast page: message line, 12-hour chart, 4 days. */
static void build_forecast(lv_obj_t *t) {
  fc_note = ui_label(t, &lv_font_montserrat_14, C_WATCH, 8, 4);
  lv_obj_set_width(fc_note, 560);
  // Not scrolling: a moving label redraws the whole (rotated) screen ~30 times a
  // second, which starves touch. Long messages end in "..." instead.
  lv_label_set_long_mode(fc_note, LV_LABEL_LONG_DOT);
  fc_clock = ui_label(t, &lv_font_montserrat_14, C_DIM, 590, 4);

  fc_chart = lv_obj_create(t);
  lv_obj_remove_style_all(fc_chart);
  lv_obj_set_size(fc_chart, 352, 146);
  lv_obj_set_pos(fc_chart, 4, 24);
  lv_obj_clear_flag(fc_chart, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(fc_chart, chart_draw, LV_EVENT_DRAW_MAIN, NULL);

  for (int k = 0; k < 4; k++) {
    int x = 362 + k * 69;
    day_name[k] = ui_centered(t, &lv_font_montserrat_14, C_TEXT, x, 26, 69);
    day_icon[k] = make_icon(t, 56, 40);
    lv_obj_set_pos(day_icon[k], x + 6, 46);
    day_temp[k] = ui_centered(t, &lv_font_montserrat_16, C_TEXT, x, 90, 69);
    lv_label_set_recolor(day_temp[k], true);
    day_rain[k] = ui_centered(t, &lv_font_montserrat_12, C_RAIN, x, 116, 69);
    day_gust[k] = ui_centered(t, &lv_font_montserrat_12, C_WIND, x, 136, 69);
  }
}

/**
 * @brief Slide to page @p idx. @p dir +1 slides in from the right (next),
 *        -1 from the left (previous).
 */
static void show_page(int idx, int dir) {
  idx = (idx % n_pages + n_pages) % n_pages;
  if (idx == cur_page) return;
  cur_page = idx;
  const uint32_t ms = 220;
  anim_until = lv_tick_get() + ms + 20;
  lv_scr_load_anim(pages[idx], dir > 0 ? LV_SCR_LOAD_ANIM_MOVE_LEFT : LV_SCR_LOAD_ANIM_MOVE_RIGHT, ms, 0, false);
}

/** @brief Swipe handler on every page: left = next, right = previous, wrapping round. */
static void on_gesture(lv_event_t *e) {
  if ((int32_t)(lv_tick_get() - anim_until) < 0) return;  // still sliding
  lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_get_act());
  if (d == LV_DIR_LEFT || d == LV_DIR_RIGHT) lv_indev_wait_release(lv_indev_get_act());  // a swipe is not a tap
  if (d == LV_DIR_LEFT) show_page(cur_page + 1, +1);
  else if (d == LV_DIR_RIGHT) show_page(cur_page - 1, -1);
}

lv_obj_t *ui_new_page() {
  lv_obj_t *p = lv_obj_create(NULL);
  lv_obj_set_style_bg_color(p, C_BG, 0);
  lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
  lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(p, on_gesture, LV_EVENT_GESTURE, NULL);
  if (n_pages < MAX_PAGES) pages[n_pages++] = p;
  return p;
}

lv_obj_t *ui_canvas(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t draw_cb) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(o, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
  return o;
}

lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, const char *txt, lv_color_t bg,
                    lv_event_cb_t cb, void *user, const lv_font_t *f) {
  lv_obj_t *b = lv_btn_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, bg, 0);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_bg_color(b, C_PANEL, LV_STATE_DISABLED);
  lv_obj_set_style_text_color(b, C_LINE, LV_STATE_DISABLED);
  lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  lv_obj_t *l = lv_label_create(b);
  lv_obj_set_style_text_font(l, f, 0);
  lv_label_set_text(l, txt);
  lv_obj_center(l);
  return b;
}

void ui_button_text(lv_obj_t *btn, const char *txt) {
  lv_obj_t *l = lv_obj_get_child(btn, 0);
  if (strcmp(lv_label_get_text(l), txt)) lv_label_set_text(l, txt);
}

void ui_button_enable(lv_obj_t *btn, bool on) {
  if (on) lv_obj_clear_state(btn, LV_STATE_DISABLED);
  else lv_obj_add_state(btn, LV_STATE_DISABLED);
}

/** @brief Queue a button press for main.cpp (the LVGL task must not do network calls). */
void ui_queue(UiActionKind kind, float temp, int minutes) {
  pending.temp = temp;
  pending.minutes = minutes;
  pending.kind = kind;
}

bool ui_take_action(UiAction &a) {
  if (pending.kind == ACT_NONE) return false;
  a = pending;
  pending.kind = ACT_NONE;
  return true;
}

/** @brief lv_timer callback that hides the toast. */
static void toast_hide(lv_timer_t *t) {
  lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
  lv_timer_pause(t);
}

void ui_toast(const char *msg) {
  lv_label_set_text(toast, msg);
  lv_obj_clear_flag(toast, LV_OBJ_FLAG_HIDDEN);
  lv_timer_reset(toast_timer);
  lv_timer_resume(toast_timer);
}

void ui_init() {
  memset(&D, 0, sizeof D);

  lv_obj_t *now = ui_new_page();
  build_now(now);
  build_forecast(ui_new_page());
  ui_build_map(ui_new_page());
  ui_build_car(ui_new_page());
  ui_build_heating(ui_new_page());
  ui_build_lights(ui_new_page());
  cur_page = 0;
  lv_scr_load(now);

  // Messages sit on the top layer so they show over whichever page is up.
  status_box = lv_obj_create(lv_layer_top());
  lv_obj_set_size(status_box, 640, 172);
  lv_obj_set_style_bg_color(status_box, C_BG, 0);
  lv_obj_set_style_bg_opa(status_box, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(status_box, 0, 0);
  lv_obj_set_style_radius(status_box, 0, 0);
  status_lbl = lv_label_create(status_box);
  lv_obj_set_width(status_lbl, 600);
  lv_obj_set_style_text_font(status_lbl, &lv_font_montserrat_20, 0);
  lv_obj_set_style_text_color(status_lbl, C_TEXT, 0);
  lv_obj_set_style_text_align(status_lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(status_lbl, LV_LABEL_LONG_WRAP);
  lv_obj_center(status_lbl);
  lv_label_set_text(status_lbl, "LumaStrip starting...");

  toast = lv_label_create(lv_layer_top());
  lv_obj_set_style_bg_color(toast, lv_color_hex(0x26303c), 0);
  lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(toast, C_TEXT, 0);
  lv_obj_set_style_text_font(toast, &lv_font_montserrat_16, 0);
  lv_obj_set_style_pad_all(toast, 10, 0);
  lv_obj_set_style_radius(toast, 10, 0);
  lv_obj_set_style_max_width(toast, 560, 0);
  lv_label_set_long_mode(toast, LV_LABEL_LONG_WRAP);
  lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -8);
  lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
  toast_timer = lv_timer_create(toast_hide, 4000, NULL);
  lv_timer_pause(toast_timer);
}

void ui_status(const char *msg) {
  if (msg) {
    lv_label_set_text(status_lbl, msg);
    lv_obj_clear_flag(status_box, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(status_box, LV_OBJ_FLAG_HIDDEN);
  }
}

void ui_clock(const char *hhmm) {
  if (strcmp(lv_label_get_text(now_clock), hhmm)) {
    lv_label_set_text(now_clock, hhmm);
    lv_label_set_text(fc_clock, hhmm);
  }
}

void ui_next_page() { show_page(cur_page + 1, +1); }

static const char *tend_symbol(const char *t) {
  if (!strcmp(t, "rising")) return " " LV_SYMBOL_UP;
  if (!strcmp(t, "falling")) return " " LV_SYMBOL_DOWN;
  return "";
}

void ui_update(const StripData &d, bool is_night) {
  D = d;
  night = is_night;
  char b[96], t1[12], t2[12];

  if (D.hasNow) {
    set_icon(now_icon, D.icon);
    lv_label_set_text(now_text, D.text);
    fmt_temp(t1, sizeof t1, D.temp);
    lv_label_set_text(now_temp, t1);
    lv_obj_set_style_text_color(now_temp, D.temp < 3 ? C_COLD : (D.temp > 22 ? C_WARM : C_TEXT), 0);
    fmt_temp(t1, sizeof t1, D.feels);
    snprintf(b, sizeof b, "Feels like %s", t1);
    lv_label_set_text(now_feels, b);
    fmt_temp(t1, sizeof t1, D.hi);
    fmt_temp(t2, sizeof t2, D.lo);
    snprintf(b, sizeof b, "#ffa040 " LV_SYMBOL_UP "# %s   #6cc4ff " LV_SYMBOL_DOWN "# %s", t1, t2);
    lv_label_set_text(now_hilo, b);
    if (D.strikes > 0) snprintf(b, sizeof b, "Lightning: %d strikes in 3 h", D.strikes);
    else snprintf(b, sizeof b, "%s %.1f mm today", D.raining ? "Raining," : "Rain", D.rain);
    lv_label_set_text(now_rain, b);
    lv_obj_set_style_text_color(now_rain, D.strikes > 0 ? C_SUN : C_RAIN, 0);
    snprintf(b, sizeof b, "Sun %s - %s   UV %.0f", D.rise, D.set, D.uv);
    lv_label_set_text(now_sun, b);

    snprintf(b, sizeof b, "%d%%", D.rh);
    lv_label_set_text(val_rh, b);
    snprintf(b, sizeof b, "%d%s", D.pres, tend_symbol(D.tend));
    lv_label_set_text(val_pres, b);
    if (num_ok(D.gustToday)) snprintf(b, sizeof b, "%.0f %s", D.gustToday, D.wu);
    else snprintf(b, sizeof b, "--");
    lv_label_set_text(val_gust, b);

    lv_label_set_text(cmp_from, D.from);
    snprintf(b, sizeof b, num_ok(D.wind) ? "%.0f" : "--", D.wind);
    lv_label_set_text(cmp_speed, b);
    lv_label_set_text(cmp_unit, D.wu);
    snprintf(b, sizeof b, num_ok(D.gust) ? "gust %.0f" : "", D.gust);
    lv_label_set_text(cmp_gust, b);
  } else {
    set_icon(now_icon, "");
    lv_label_set_text(now_text, "Station quiet");
    lv_label_set_text(now_temp, "--");
  }
  lv_obj_invalidate(compass);

  lv_label_set_text(fc_note, D.note[0] ? D.note : "Next 12 hours");
  lv_obj_set_style_text_color(fc_note, D.note[0] ? C_WATCH : C_DIM, 0);
  lv_obj_invalidate(fc_chart);
  for (int k = 0; k < 4; k++) {
    if (k >= D.nd) {
      lv_label_set_text(day_name[k], "");
      set_icon(day_icon[k], "");
      lv_label_set_text(day_temp[k], "");
      lv_label_set_text(day_rain[k], "");
      lv_label_set_text(day_gust[k], "");
      continue;
    }
    const Day &y = D.days[k];
    lv_label_set_text(day_name[k], y.d);
    set_icon(day_icon[k], D.days[k].i);
    fmt_temp(t1, sizeof t1, y.hi);
    fmt_temp(t2, sizeof t2, y.lo);
    snprintf(b, sizeof b, "%s #8a96a3 %s#", t1, t2);
    lv_label_set_text(day_temp[k], b);
    if (y.r >= 0.1f) snprintf(b, sizeof b, "%.1f mm", y.r);
    else snprintf(b, sizeof b, "dry");
    lv_label_set_text(day_rain[k], b);
    snprintf(b, sizeof b, num_ok(y.g) ? "gust %.0f" : "", y.g);
    lv_label_set_text(day_gust[k], b);
  }
  ui_map_update(D);
}
