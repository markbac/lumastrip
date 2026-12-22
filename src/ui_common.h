/**
 * @file ui_common.h
 * @brief Colours and small drawing/layout helpers shared by the page files
 *        (ui.cpp, ui_map.cpp, ui_home.cpp). Internal to the UI.
 */
#pragma once
#include <math.h>
#include "lvgl.h"

/// @name Colours (dark theme)
/// @{
#define C_BG lv_color_hex(0x05080c)     ///< Background.
#define C_PANEL lv_color_hex(0x121922)  ///< Buttons and panels.
#define C_TEXT lv_color_hex(0xf2f5f8)   ///< Main text.
#define C_DIM lv_color_hex(0x8a96a3)    ///< Captions, secondary text.
#define C_LINE lv_color_hex(0x2a323c)   ///< Axis and divider lines.
#define C_WARM lv_color_hex(0xffa040)   ///< Temperature line, warm values, heating.
#define C_COLD lv_color_hex(0x6cc4ff)   ///< Cold values.
#define C_RAIN lv_color_hex(0x3d9bff)   ///< Rain.
#define C_WIND lv_color_hex(0x2ed3b7)   ///< Wind, pressure history, charging.
#define C_SUN lv_color_hex(0xffd54a)    ///< Sun, lightning.
#define C_CLOUD lv_color_hex(0xc9d1da)  ///< Clouds.
#define C_STORM lv_color_hex(0x7d8794)  ///< Storm clouds.
#define C_MOON lv_color_hex(0xe8e2c8)   ///< Moon.
#define C_WATCH lv_color_hex(0xffb340)  ///< Station messages worth a look.
/// @}

/// @name Draw helpers: call only from an LV_EVENT_DRAW_MAIN callback
/// @{
void ui_dot(lv_draw_ctx_t *ctx, int cx, int cy, int r, lv_color_t c);
void ui_box(lv_draw_ctx_t *ctx, int x1, int y1, int x2, int y2, int radius, lv_color_t c, lv_opa_t opa = LV_OPA_COVER);
void ui_line(lv_draw_ctx_t *ctx, int x1, int y1, int x2, int y2, int w, lv_color_t c, lv_opa_t opa = LV_OPA_COVER);
void ui_text(lv_draw_ctx_t *ctx, int cx, int y, const char *s, const lv_font_t *f, lv_color_t c);
/// @}

/// @name Layout helpers
/// @{
/** @brief Label with font, colour and position. */
lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, int x, int y, const char *s = "");
/** @brief Label @p w wide with centred text. */
lv_obj_t *ui_centered(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, int x, int y, int w);
/** @brief Empty object that draws itself with @p draw_cb (no background, not clickable). */
lv_obj_t *ui_canvas(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t draw_cb);
/** @brief Rounded button with a centred label; returns the button. The label is its first child. */
lv_obj_t *ui_button(lv_obj_t *parent, int x, int y, int w, int h, const char *text, lv_color_t bg,
                    lv_event_cb_t cb, void *user = nullptr, const lv_font_t *f = &lv_font_montserrat_16);
/** @brief Change a button's text. */
void ui_button_text(lv_obj_t *btn, const char *text);
/** @brief Enable or grey out a button. */
void ui_button_enable(lv_obj_t *btn, bool on);
/// @}

#include "ui.h"

/** @brief Queue a button press for main.cpp to carry out (see ui_take_action()). */
void ui_queue(UiActionKind kind, float temp = NAN, int minutes = 0);

/** @brief A new full-screen page (an LVGL screen) that swipes left/right in the page loop. */
lv_obj_t *ui_new_page();

/// @name Pages in other files
/// @{
void ui_build_map(lv_obj_t *page);
/** @brief Refresh the map page from the latest strip data (pressure panel). */
void ui_map_update(const StripData &d);
void ui_build_car(lv_obj_t *page);
void ui_build_heating(lv_obj_t *page);
void ui_build_lights(lv_obj_t *page);
/// @}
