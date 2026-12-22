/**
 * @file ui_home.cpp
 * @brief The Car and Heating pages (see ui.h).
 *
 * Both show what LumaBoard reports and offer one or two buttons. A button only
 * queues a UiAction; main.cpp makes the call to LumaBoard, shows the answer
 * with ui_toast() and fetches the new state.
 */
#include <stdio.h>
#include <math.h>
#include <string.h>

#include "car_shapes.h"
#include "ui.h"
#include "ui_common.h"

static CarData car;   ///< Last car state shown.
static HeatData heat; ///< Last heating state shown.

// ---------------------------------------------------------------- Car

static lv_obj_t *car_pic, *car_name, *car_words, *car_big, *car_mode, *car_btn, *car_help;

/**
 * @brief A car drawn from its traced side profile (car_shapes.h, made by
 *        tools/trace_car.py from side photos): runs of body and glass on a
 *        150 x 66 grid, wheels drawn on top.
 */
struct CarLook {
  const char *match[3];       ///< Any of these in the charger's car name picks this car.
  const uint8_t (*runs)[4];   ///< y, x0, x1, kind (1 body, 2 glass).
  int nRuns;
  uint32_t paint;             ///< Body colour.
  uint8_t wx[2];              ///< Wheel centres (canvas x).
  uint8_t r;                  ///< Wheel radius (canvas pixels).
};

#define RUNS(a) a, (int)(sizeof a / sizeof a[0])
static const CarLook LOOKS[] = {
    {{"Q8", "e-tron", nullptr}, RUNS(CAR_Q8), 0xc3c8cd, {25, 120}, 12},          // silver
    {{"Enyaq", nullptr, nullptr}, RUNS(CAR_ENYAQ), 0x5f6b45, {28, 120}, 13},     // olive green
    {{"Elroq", nullptr, nullptr}, RUNS(CAR_ELROQ), 0x6e767c, {25, 126}, 13},     // steel grey
};
#define CAR_WHEEL_Y 48  ///< Wheel centre line on the canvas (grid y 32 x 1.5).

/** @brief The look for the charger's car name (e.g. "Audi Q8 e-tron Sportback"); the first if none match. */
static const CarLook &look_for(const char *name) {
  for (const CarLook &l : LOOKS)
    for (const char *m : l.match)
      if (m && strstr(name, m)) return l;
  return LOOKS[0];
}

/** @brief Draw callback: the plugged-in car in its own colour, with a bolt while charging. */
static void car_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const CarLook &l = look_for(car.car);
  int ox = a.x1, oy = a.y1 + 18;
  bool dim = !strcmp(car.status, "unplugged");
  lv_color_t paint = lv_color_hex(l.paint), glass = lv_color_hex(0x1a2128);
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_opa = dim ? LV_OPA_60 : LV_OPA_COVER;
  for (int k = 0; k < l.nRuns; k++) {
    const uint8_t *r = l.runs[k];
    lv_area_t box = {(lv_coord_t)(ox + r[1]), (lv_coord_t)(oy + r[0]), (lv_coord_t)(ox + r[2]), (lv_coord_t)(oy + r[0])};
    d.bg_color = r[3] == 2 ? glass : paint;
    lv_draw_rect(ctx, &d, &box);
  }
  for (int w = 0; w < 2; w++) {
    int cx = ox + l.wx[w], cy = oy + CAR_WHEEL_Y;
    ui_dot(ctx, cx, cy, l.r + 2, C_BG);
    ui_dot(ctx, cx, cy, l.r, lv_color_hex(0x16181b));
    ui_dot(ctx, cx, cy, l.r * 62 / 100, lv_color_hex(0x969ca2));
    ui_dot(ctx, cx, cy, l.r / 5 + 1, lv_color_hex(0x3c4046));
  }
  if (car.charging) {
    int bx = ox + 78, by = oy + 22;
    lv_point_t p[6] = {{(lv_coord_t)(bx + 4), (lv_coord_t)(by - 2)}, {(lv_coord_t)(bx - 10), (lv_coord_t)(by + 16)},
                       {(lv_coord_t)(bx - 1), (lv_coord_t)(by + 16)}, {(lv_coord_t)(bx - 6), (lv_coord_t)(by + 32)},
                       {(lv_coord_t)(bx + 10), (lv_coord_t)(by + 12)}, {(lv_coord_t)(bx + 1), (lv_coord_t)(by + 12)}};
    lv_draw_rect_dsc_t b;
    lv_draw_rect_dsc_init(&b);
    b.bg_color = C_SUN;
    b.bg_opa = LV_OPA_COVER;
    lv_draw_polygon(ctx, &b, p, 6);
  }
}

/** @brief "Charge now" / "Back to smart" pressed. */
static void car_pressed(lv_event_t *e) { ui_queue(car.maxCharge ? ACT_CAR_SMART : ACT_CAR_FULL); }

void ui_build_car(lv_obj_t *p) {
  car_pic = ui_canvas(p, 8, 20, 152, 110, car_draw);
  car_name = ui_centered(p, &lv_font_montserrat_14, C_DIM, 0, 140, 166);
  lv_label_set_long_mode(car_name, LV_LABEL_LONG_DOT);
  ui_label(p, &lv_font_montserrat_12, C_DIM, 176, 10, "CAR CHARGING");
  car_words = ui_label(p, &lv_font_montserrat_24, C_TEXT, 176, 28, "Waiting for the charger...");
  lv_obj_set_width(car_words, 250);
  lv_label_set_long_mode(car_words, LV_LABEL_LONG_WRAP);
  car_big = ui_label(p, &lv_font_montserrat_48, C_WIND, 176, 86, "");
  car_mode = ui_label(p, &lv_font_montserrat_16, C_DIM, 176, 140, "");
  car_btn = ui_button(p, 440, 24, 190, 76, "Charge now", C_WARM, car_pressed, nullptr, &lv_font_montserrat_24);
  car_help = ui_centered(p, &lv_font_montserrat_12, C_DIM, 432, 108, 206);
  lv_label_set_long_mode(car_help, LV_LABEL_LONG_WRAP);
}

/** @brief Ohme profile name without the model years, e.g. "Skoda Elroq". */
static void short_car_name(const char *in, char *out, size_t n) {
  strlcpy(out, in, n);
  char *paren = strchr(out, '(');
  if (paren) *paren = 0;
  size_t len = strlen(out);
  while (len && out[len - 1] == ' ') out[--len] = 0;
}

void ui_car(const CarData &c) {
  car = c;
  char b[64];
  if (!c.known) return;
  if (!c.configured || c.error[0]) {
    lv_label_set_text(car_words, c.configured ? c.error : "Car charging isn't set up in LumaBoard");
    lv_label_set_text(car_big, "");
    lv_label_set_text(car_mode, "");
    lv_label_set_text(car_name, "");
    ui_button_enable(car_btn, false);
    lv_label_set_text(car_help, "");
    lv_obj_invalidate(car_pic);
    return;
  }
  short_car_name(c.car, b, sizeof b);
  lv_label_set_text(car_name, b[0] ? b : "No car chosen");
  bool on_charge = c.charging || c.maxCharge;
  lv_label_set_text(car_words, c.charging ? "Charging" : c.words);
  if (c.charging) {
    snprintf(b, sizeof b, "%.1f kW", c.kw);
    lv_label_set_text(car_big, b);
  } else {
    lv_label_set_text(car_big, "");
  }
  const char *mode = !strcmp(c.mode, "max_charge") ? "Full speed" : !strcmp(c.mode, "smart_charge") ? "Smart charging (cheap rate)" : "";
  lv_label_set_text(car_mode, mode);
  lv_obj_set_y(car_mode, c.charging ? 142 : 100);

  if (c.maxCharge) {
    ui_button_text(car_btn, "Back to smart");
    lv_obj_set_style_bg_color(car_btn, C_PANEL, 0);
    ui_button_enable(car_btn, c.canSwitch);
    lv_label_set_text(car_help, "Charging at full speed now. Tap to go back to cheap-rate charging.");
  } else {
    ui_button_text(car_btn, "Charge now");
    lv_obj_set_style_bg_color(car_btn, C_WARM, 0);
    ui_button_enable(car_btn, c.canStart);
    lv_label_set_text(car_help, c.canStart ? "Full speed until it's full, at the normal rate." : "Plug the car in to charge now.");
  }
  (void)on_charge;
  lv_obj_invalidate(car_pic);
}

// ---------------------------------------------------------------- Heating

static lv_obj_t *flame, *heat_now, *heat_set, *heat_state, *heat_boost;
static lv_obj_t *btn_minus, *btn_plus, *lbl_temp, *btn_len[4], *btn_go, *btn_cancel;
static float choose_temp = NAN;  ///< Boost temperature on the +/- control.
static bool chosen_by_hand;      ///< The +/- was touched: stop following the thermostat.
static int choose_len = 1;       ///< Index into LENGTHS.
static const int LENGTHS[4] = {30, 60, 120, 180};
static const char *LENGTH_TEXT[4] = {"30m", "1h", "2h", "3h"};

/** @brief Draw callback: a flame, orange while the boiler is firing. */
static void flame_draw(lv_event_t *e) {
  lv_obj_t *obj = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  int cx = (a.x1 + a.x2) / 2, by = a.y2 - 6, h = lv_area_get_height(&a) - 12;
  bool on = heat.heating || heat.boost;
  lv_color_t outer = heat.heating ? C_WARM : (on ? lv_color_hex(0x9a6a30) : C_STORM);
  lv_color_t inner = heat.heating ? C_SUN : C_LINE;
  // A teardrop: circle at the bottom with a triangle rising to a point.
  int r = h * 30 / 100;
  ui_dot(ctx, cx, by - r, r, outer);
  lv_point_t t[3] = {{(lv_coord_t)(cx - r + 2), (lv_coord_t)(by - r - 4)}, {(lv_coord_t)(cx + r - 2), (lv_coord_t)(by - r - 4)},
                     {(lv_coord_t)(cx + r / 3), (lv_coord_t)(by - h)}};
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_color = outer;
  d.bg_opa = LV_OPA_COVER;
  lv_draw_polygon(ctx, &d, t, 3);
  ui_dot(ctx, cx, by - r * 7 / 10, r / 2, inner);
}

/** @brief Show the chosen boost temperature and length on the controls. */
static void show_choice() {
  char b[16];
  if (isnan(choose_temp)) snprintf(b, sizeof b, "--");
  else snprintf(b, sizeof b, "%.1f°", choose_temp);
  lv_label_set_text(lbl_temp, b);
  for (int k = 0; k < 4; k++) {
    lv_obj_set_style_bg_color(btn_len[k], k == choose_len ? C_WARM : C_PANEL, 0);
    lv_obj_set_style_text_color(btn_len[k], k == choose_len ? C_BG : C_TEXT, 0);
  }
}

/** @brief -/+ pressed: change the boost temperature by half a degree. */
static void temp_step(lv_event_t *e) {
  int step = (int)(intptr_t)lv_event_get_user_data(e);
  if (isnan(choose_temp)) return;
  choose_temp += step * 0.5f;
  if (choose_temp < heat.minT) choose_temp = heat.minT;
  if (choose_temp > heat.maxT) choose_temp = heat.maxT;
  chosen_by_hand = true;
  show_choice();
}

/** @brief A length button pressed. */
static void len_pick(lv_event_t *e) {
  choose_len = (int)(intptr_t)lv_event_get_user_data(e);
  show_choice();
}

/** @brief Boost pressed: chosen temperature and time, or HA's own boost script. */
static void boost_go(lv_event_t *e) {
  if (heat.canChoose) ui_queue(ACT_BOOST, choose_temp, LENGTHS[choose_len]);
  else ui_queue(ACT_BOOST, NAN, 0);
  chosen_by_hand = false;
}

/** @brief Cancel pressed. */
static void boost_cancel(lv_event_t *e) { ui_queue(ACT_BOOST_CANCEL); }

void ui_build_heating(lv_obj_t *p) {
  flame = ui_canvas(p, 14, 30, 90, 110, flame_draw);
  ui_label(p, &lv_font_montserrat_12, C_DIM, 120, 8, "INDOOR");
  heat_now = ui_label(p, &lv_font_montserrat_48, C_TEXT, 118, 22, "--");
  heat_set = ui_label(p, &lv_font_montserrat_16, C_DIM, 120, 80, "");
  heat_state = ui_label(p, &lv_font_montserrat_16, C_TEXT, 120, 104, "Waiting for the heating...");
  heat_boost = ui_label(p, &lv_font_montserrat_14, C_WARM, 120, 132, "");
  lv_obj_set_width(heat_boost, 220);
  lv_label_set_long_mode(heat_boost, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(heat_state, 220);
  lv_label_set_long_mode(heat_state, LV_LABEL_LONG_DOT);

  int x = 352;
  btn_minus = ui_button(p, x, 8, 56, 46, LV_SYMBOL_MINUS, C_PANEL, temp_step, (void *)(intptr_t)-1);
  lbl_temp = ui_centered(p, &lv_font_montserrat_28, C_TEXT, x + 56, 16, 110);
  btn_plus = ui_button(p, x + 166, 8, 56, 46, LV_SYMBOL_PLUS, C_PANEL, temp_step, (void *)(intptr_t)1);
  for (int k = 0; k < 4; k++)
    btn_len[k] = ui_button(p, x + k * 57, 62, 52, 40, LENGTH_TEXT[k], C_PANEL, len_pick, (void *)(intptr_t)k);
  btn_go = ui_button(p, x, 112, 132, 52, "Boost", C_WARM, boost_go, nullptr, &lv_font_montserrat_20);
  btn_cancel = ui_button(p, x + 140, 112, 82, 52, "Cancel", C_PANEL, boost_cancel);
  // The controls sit at the right edge; nudge everything so it ends 8 px in.
  show_choice();
}

/** @brief Show or hide the temperature/length controls. */
static void choose_controls(bool on) {
  lv_obj_t *all[] = {btn_minus, btn_plus, lbl_temp, btn_len[0], btn_len[1], btn_len[2], btn_len[3]};
  for (lv_obj_t *o : all) {
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  }
}

void ui_heat(const HeatData &h) {
  heat = h;
  char b[80];
  if (!h.known) return;
  if (!h.configured || h.error[0]) {
    lv_label_set_text(heat_now, "--");
    lv_label_set_text(heat_set, "");
    lv_label_set_text(heat_state, h.configured ? h.error : "Heating isn't set up in LumaBoard");
    lv_label_set_text(heat_boost, "");
    choose_controls(false);
    ui_button_enable(btn_go, false);
    lv_obj_add_flag(btn_cancel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(flame);
    return;
  }
  if (isnan(h.current)) snprintf(b, sizeof b, "--");
  else snprintf(b, sizeof b, "%.1f°", h.current);
  lv_label_set_text(heat_now, b);
  if (isnan(h.target)) b[0] = 0;
  else snprintf(b, sizeof b, "Thermostat set to %.1f°", h.target);
  lv_label_set_text(heat_set, b);

  const char *state = strcmp(h.mode, "heat") ? "Heating switched off" : h.eco ? "Eco mode" : h.heating ? "Heating now" : "Not heating now";
  lv_label_set_text(heat_state, state);
  lv_obj_set_style_text_color(heat_state, h.heating ? C_WARM : C_TEXT, 0);
  if (h.boost) {
    if (!isnan(h.previous)) snprintf(b, sizeof b, "Boost until %s, then back to %.1f°", h.ends[0] ? h.ends : "?", h.previous);
    else snprintf(b, sizeof b, "Boost until %s", h.ends[0] ? h.ends : "?");
    lv_label_set_text(heat_boost, b);
  } else {
    lv_label_set_text(heat_boost, "");
  }

  // Follow the thermostat (one degree above it) until someone uses +/-.
  if (!chosen_by_hand && !isnan(h.target)) {
    float want = h.target + 1.0f;
    if (want < h.minT) want = h.minT;
    if (want > h.maxT) want = h.maxT;
    choose_temp = want;
  }
  choose_controls(h.canChoose);
  show_choice();
  bool can_boost = h.canBoost && !strcmp(h.mode, "heat") && !h.eco;
  ui_button_enable(btn_go, can_boost);
  ui_button_text(btn_go, h.boost ? "Boost again" : "Boost");
  if (h.boost && h.canCancel) lv_obj_clear_flag(btn_cancel, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(btn_cancel, LV_OBJ_FLAG_HIDDEN);
  lv_obj_invalidate(flame);
}

void ui_busy(UiActionKind kind) {
  if (kind == ACT_CAR_FULL || kind == ACT_CAR_SMART) {
    ui_button_text(car_btn, "Working...");
    ui_button_enable(car_btn, false);
  } else if (kind == ACT_BOOST || kind == ACT_BOOST_CANCEL) {
    ui_button_text(kind == ACT_BOOST ? btn_go : btn_cancel, "Working...");
  }
}

// ---------------------------------------------------------------- Lights

static LightsData lights;
static lv_obj_t *light_btn[6], *light_msg;

/** @brief Colour a light's button for on/off. */
static void light_look(int k) {
  bool on = lights.on[k];
  lv_obj_set_style_bg_color(light_btn[k], on ? C_SUN : C_PANEL, 0);
  lv_obj_set_style_text_color(light_btn[k], on ? C_BG : C_TEXT, 0);
  char b[48];
  snprintf(b, sizeof b, "%s\n%s", lights.name[k], !lights.ok[k] ? "?" : on ? "On" : "Off");
  ui_button_text(light_btn[k], b);
}

/** @brief A light pressed: flip it now on screen, then ask LumaBoard. */
static void light_pressed(lv_event_t *e) {
  int k = (int)(intptr_t)lv_event_get_user_data(e);
  if (k >= lights.n) return;
  lights.on[k] = !lights.on[k];
  light_look(k);
  ui_queue(ACT_LIGHT, lights.on[k] ? 1.0f : 0.0f, k);
}

void ui_build_lights(lv_obj_t *p) {
  ui_label(p, &lv_font_montserrat_12, C_DIM, 10, 6, "LIGHTS");
  for (int k = 0; k < 6; k++) {
    light_btn[k] = ui_button(p, 0, 0, 10, 10, "", C_PANEL, light_pressed, (void *)(intptr_t)k, &lv_font_montserrat_20);
    lv_obj_set_style_text_align(lv_obj_get_child(light_btn[k], 0), LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(light_btn[k], LV_OBJ_FLAG_HIDDEN);
  }
  light_msg = ui_centered(p, &lv_font_montserrat_20, C_DIM, 0, 70, 640);
  lv_label_set_text(light_msg, "Waiting for the lights...");
}

void ui_lights(const LightsData &l) {
  if (!l.known) return;
  lights = l;
  if (!l.configured || l.error[0] || l.n == 0) {
    for (int k = 0; k < 6; k++) lv_obj_add_flag(light_btn[k], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(light_msg, !l.configured ? "Choose lights in LumaBoard's settings" : l.error[0] ? l.error : "No lights chosen");
    lv_obj_clear_flag(light_msg, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_add_flag(light_msg, LV_OBJ_FLAG_HIDDEN);
  // One row of up to three big buttons, or two rows for four to six.
  int rows = l.n > 3 ? 2 : 1, cols = (l.n + rows - 1) / rows;
  int gap = 10, top = 26, w = (640 - gap * (cols + 1)) / cols, h = (172 - top - gap * rows) / rows;
  for (int k = 0; k < 6; k++) {
    if (k >= l.n) {
      lv_obj_add_flag(light_btn[k], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    int r = k / cols, c = k % cols;
    lv_obj_set_pos(light_btn[k], gap + c * (w + gap), top + r * (h + gap));
    lv_obj_set_size(light_btn[k], w, h);
    lv_obj_clear_flag(light_btn[k], LV_OBJ_FLAG_HIDDEN);
    ui_button_enable(light_btn[k], l.ok[k]);
    light_look(k);
  }
}
