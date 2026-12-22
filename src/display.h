/**
 * @file display.h
 * @brief Panel, backlight, touch, auto-rotate and the LVGL task for the
 *        Waveshare ESP32-S3-Touch-LCD-3.49 V2.
 *
 * The panel is physically 172x640 (portrait). LVGL draws a 640x172 landscape
 * frame and display.c rotates each frame in software before sending it over
 * QSPI. When the board is turned upside down the rotation is 180 degrees the
 * other way, and touch coordinates are flipped to match.
 *
 * LVGL runs in its own FreeRTOS task on core 0. Any other task that touches
 * LVGL objects must hold the lock: display_lock() ... display_unlock().
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start I2C, the IO expander, the panel, LVGL, touch and the LVGL task.
 *
 * Leaves the backlight off; call display_backlight() once the first screen
 * is built so nothing half-drawn is shown.
 */
void display_init(void);

/**
 * @brief Take the LVGL lock before changing any LVGL object.
 * @param timeout_ms How long to wait, or -1 to wait for ever.
 * @return true if the lock was taken (then call display_unlock()).
 */
bool display_lock(int timeout_ms);

/** @brief Release the lock taken by display_lock(). */
void display_unlock(void);

/**
 * @brief Set the backlight.
 * @param level 0 switches it off (via the expander's BL_EN), 1-255 is brightness.
 */
void display_backlight(uint8_t level);

/** @brief millis()-style time of the last touch, 0 if never touched. */
uint32_t display_last_touch_ms(void);

/**
 * @brief Has the screen been touched since the last call?
 * @return true once after each touch, then false until touched again.
 */
bool display_take_touch(void);

/**
 * @brief Draw the picture the other way up (180 degrees) and flip touch to match.
 * @param flipped true when the board stands upside down.
 */
void display_set_flipped(bool flipped);

/** @brief Is the picture currently flipped? */
bool display_flipped(void);

/**
 * @brief Switch on the QMI8658 accelerometer used for auto-rotate.
 * @return false if the chip did not answer (auto-rotate is then skipped).
 */
bool imu_init(void);

/**
 * @brief Read the accelerometer.
 * @param[out] x,y,z Acceleration per axis; 8192 = 1 g (range +-4 g).
 * @return false if the I2C read failed.
 */
bool imu_accel(int16_t *x, int16_t *y, int16_t *z);

#ifdef __cplusplus
}
#endif
