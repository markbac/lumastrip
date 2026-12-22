/**
 * @file display.c
 * @brief Panel, backlight, touch, accelerometer and the LVGL task (see display.h).
 *
 * Adapted from Waveshare's ESP32-S3-Touch-LCD-3.49-V2 example 09_LVGL_V8_Test
 * (Apache-2.0). Differences: landscape only, 180-degree flip for auto-rotate,
 * brightness control and a touch timestamp for the backlight logic.
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "lvgl.h"
#include "user_config.h"
#include "board/i2c_bsp.h"
#include "board/axs15231b/esp_lcd_axs15231b.h"
#include "board/tca9554/esp_io_expander_tca9554.h"
#include "display.h"

#define TICK_MS 5  ///< LVGL tick period, ms.

static SemaphoreHandle_t lvgl_mux;   ///< Guards every LVGL call.
static SemaphoreHandle_t flush_sem;  ///< Given by the SPI driver when a chunk has been sent.
static uint16_t *dma_buf[2];  ///< Two internal-RAM strips (64 panel rows each) the SPI DMA reads in turn.
static esp_io_expander_handle_t expander;  ///< TCA9554: backlight enable, LCD reset.
static volatile uint32_t last_touch_ms;  ///< Time of the last touch, ms since boot.
static volatile bool touch_pending;  ///< Set by a touch, cleared by display_take_touch().
static volatile bool flipped;  // turned upside down: draw and touch rotated 180 degrees

static const axs15231b_lcd_init_cmd_t lcd_init_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 100},
    {0x29, (uint8_t[]){0x00}, 0, 100},
};

/** @brief SPI "chunk sent" callback (ISR): lets flush_cb() send the next chunk. */
static bool flush_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *e, void *ctx) {
  BaseType_t woken;
  xSemaphoreGiveFromISR(flush_sem, &woken);
  return false;
}

/** @brief esp_timer callback that advances LVGL's clock. */
static void tick(void *arg) { lv_tick_inc(TICK_MS); }

/**
 * @brief Rotate rows [@p j0, @p j0 + @p n) of the panel out of the landscape frame.
 *
 * Panel row j is landscape column x = j (or W-1-j when flipped); panel column i
 * is landscape row H-1-i (or i when flipped). Looping over landscape rows on the
 * outside reads the PSRAM frame in order, which keeps the cache busy with
 * useful lines; the scattered writes land in fast internal RAM.
 */
static void rotate_chunk(const uint16_t *src, uint16_t *dst, int j0, int n) {
  for (int i = 0; i < SCREEN_H; i++) {
    const uint16_t *row = src + SCREEN_W * (flipped ? i : SCREEN_H - 1 - i);
    uint16_t *out = dst + i;
    if (flipped) {
      const uint16_t *p = row + (SCREEN_W - 1 - j0);
      for (int jj = 0; jj < n; jj++, out += SCREEN_H) *out = *p--;
    } else {
      const uint16_t *p = row + j0;
      for (int jj = 0; jj < n; jj++, out += SCREEN_H) *out = *p++;
    }
  }
}

/**
 * @brief LVGL flush: rotate the 640x172 frame to the panel's 172x640 and send it.
 *
 * full_refresh is on, so @p color_map is always the whole frame (the rotation
 * needs whole frames). The panel gets it in 64-row strips through two DMA
 * buffers that take turns: one strip is rotated while the other is on the wire.
 * flush_sem counts free buffers (starts at 2; the SPI-done ISR gives one back).
 */
static void flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map) {
  int64_t t0 = esp_timer_get_time();
  const uint16_t *src = (const uint16_t *)color_map;
  esp_lcd_panel_handle_t panel = (esp_lcd_panel_handle_t)drv->user_data;
  const int rows = LVGL_DMA_BUFF_LEN / 2 / LCD_NOROT_HRES;  // 64
  int k = 0;
  for (int y = 0; y < LCD_NOROT_VRES; y += rows, k ^= 1) {
    int n = (LCD_NOROT_VRES - y) < rows ? (LCD_NOROT_VRES - y) : rows;
    xSemaphoreTake(flush_sem, portMAX_DELAY);
    rotate_chunk(src, dma_buf[k], y, n);
    esp_lcd_panel_draw_bitmap(panel, 0, y, LCD_NOROT_HRES, y + n, dma_buf[k]);
  }
  xSemaphoreTake(flush_sem, portMAX_DELAY);  // wait for both strips to finish
  xSemaphoreTake(flush_sem, portMAX_DELAY);
  xSemaphoreGive(flush_sem);
  xSemaphoreGive(flush_sem);
  lv_disp_flush_ready(drv);

  // Frame time, now and then, for tuning (pio device monitor).
  static int frames;
  static int64_t total;
  total += esp_timer_get_time() - t0;
  if (++frames == 100) {
    printf("flush: %d us per frame\n", (int)(total / frames));
    frames = 0;
    total = 0;
  }
}

/**
 * @brief LVGL touch read: ask the AXS15231B for the first touch point.
 *
 * The controller reports panel (portrait) coordinates; they are turned into
 * landscape coordinates, the other way round when the picture is flipped.
 */
static void touch_cb(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  uint8_t cmd[11] = {0xb5, 0xab, 0xa5, 0x5a, 0x0, 0x0, 0x0, 0x0e, 0x0, 0x0, 0x0};
  uint8_t buf[32] = {0};
  if (i2c_master_write_read_dev(disp_touch_dev_handle, cmd, 11, buf, 32) != ESP_OK) {
    data->state = LV_INDEV_STATE_REL;
    return;
  }
  uint16_t px = (((uint16_t)buf[2] & 0x0f) << 8) | buf[3];
  uint16_t py = (((uint16_t)buf[4] & 0x0f) << 8) | buf[5];
  if (buf[1] > 0 && buf[1] < 5) {
    if (px > SCREEN_W) px = SCREEN_W;
    if (py > SCREEN_H) py = SCREEN_H;
    data->point.x = flipped ? px : SCREEN_W - px;
    data->point.y = flipped ? py : SCREEN_H - py;
    data->state = LV_INDEV_STATE_PR;
    last_touch_ms = (uint32_t)(esp_timer_get_time() / 1000);
    touch_pending = true;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

/** @brief FreeRTOS task that runs LVGL's timers (redraws, animations, input). */
static void lvgl_task(void *arg) {
  for (;;) {
    uint32_t wait = 500;
    if (display_lock(-1)) {
      wait = lv_timer_handler();
      display_unlock();
    }
    if (wait > 500) wait = 500;
    if (wait < 5) wait = 5;
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

bool display_lock(int timeout_ms) {
  return xSemaphoreTake(lvgl_mux, timeout_ms < 0 ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

void display_unlock(void) { xSemaphoreGive(lvgl_mux); }

uint32_t display_last_touch_ms(void) { return last_touch_ms; }

bool display_take_touch(void) {
  bool t = touch_pending;
  touch_pending = false;
  return t;
}

void display_backlight(uint8_t level) {
  if (level == 0) {
    esp_io_expander_set_level(expander, EXIO_BL_EN, 0);
    return;
  }
  // The backlight pin is active low: duty 0 is full brightness.
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 255 - level);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
  esp_io_expander_set_level(expander, EXIO_BL_EN, 1);
}

void display_init(void) {
  i2c_master_Init();
  flush_sem = xSemaphoreCreateCounting(2, 2);

  // Backlight off until the first frame is drawn.
  gpio_config_t bl = {.pin_bit_mask = 1ULL << EXAMPLE_PIN_NUM_BK_LIGHT, .mode = GPIO_MODE_OUTPUT,
                      .pull_up_en = GPIO_PULLUP_DISABLE, .pull_down_en = GPIO_PULLDOWN_ENABLE, .intr_type = GPIO_INTR_DISABLE};
  ESP_ERROR_CHECK(gpio_config(&bl));
  gpio_set_level(EXAMPLE_PIN_NUM_BK_LIGHT, 1);

  i2c_master_bus_handle_t bus = NULL;
  ESP_ERROR_CHECK(i2c_master_get_bus_handle(0, &bus));
  ESP_ERROR_CHECK(esp_io_expander_new_i2c_tca9554(bus, ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000, &expander));
  esp_io_expander_set_dir(expander, EXIO_TP_INT, IO_EXPANDER_INPUT);
  esp_io_expander_set_dir(expander, EXIO_BL_EN | EXIO_LCD_RST, IO_EXPANDER_OUTPUT);
  esp_io_expander_set_level(expander, EXIO_BL_EN, 0);
  esp_io_expander_set_level(expander, EXIO_LCD_RST, 1);

  spi_bus_config_t buscfg = {};
  buscfg.data0_io_num = EXAMPLE_PIN_NUM_LCD_DATA0;
  buscfg.data1_io_num = EXAMPLE_PIN_NUM_LCD_DATA1;
  buscfg.data2_io_num = EXAMPLE_PIN_NUM_LCD_DATA2;
  buscfg.data3_io_num = EXAMPLE_PIN_NUM_LCD_DATA3;
  buscfg.sclk_io_num = EXAMPLE_PIN_NUM_LCD_PCLK;
  buscfg.max_transfer_sz = LVGL_DMA_BUFF_LEN;
  ESP_ERROR_CHECK(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO));

  esp_lcd_panel_io_handle_t io = NULL;
  esp_lcd_panel_io_spi_config_t io_config = {};
  io_config.cs_gpio_num = EXAMPLE_PIN_NUM_LCD_CS;
  io_config.dc_gpio_num = -1;
  io_config.spi_mode = 3;
  io_config.pclk_hz = 40 * 1000 * 1000;
  io_config.trans_queue_depth = 4;
  io_config.on_color_trans_done = flush_done;
  io_config.lcd_cmd_bits = 32;
  io_config.lcd_param_bits = 8;
  io_config.flags.quad_mode = true;
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_HOST, &io_config, &io));

  axs15231b_vendor_config_t vendor = {};
  vendor.flags.use_qspi_interface = 1;
  vendor.init_cmds = lcd_init_cmds;
  vendor.init_cmds_size = sizeof(lcd_init_cmds) / sizeof(lcd_init_cmds[0]);
  esp_lcd_panel_dev_config_t panel_config = {};
  panel_config.reset_gpio_num = -1;
  panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  panel_config.bits_per_pixel = 16;
  panel_config.vendor_config = &vendor;
  esp_lcd_panel_handle_t panel = NULL;
  ESP_ERROR_CHECK(esp_lcd_new_panel_axs15231b(io, &panel_config, &panel));

  esp_io_expander_set_level(expander, EXIO_LCD_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(30));
  esp_io_expander_set_level(expander, EXIO_LCD_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(250));
  esp_io_expander_set_level(expander, EXIO_LCD_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(30));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel));

  ledc_timer_config_t timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_8_BIT,
                               .timer_num = LEDC_TIMER_3, .freq_hz = 50 * 1000, .clk_cfg = LEDC_SLOW_CLK_RC_FAST};
  ledc_channel_config_t ch = {.gpio_num = EXAMPLE_PIN_NUM_BK_LIGHT, .speed_mode = LEDC_LOW_SPEED_MODE,
                              .channel = LEDC_CHANNEL_1, .intr_type = LEDC_INTR_DISABLE, .timer_sel = LEDC_TIMER_3,
                              .duty = 255, .hpoint = 0};
  ledc_timer_config(&timer);
  ledc_channel_config(&ch);

  lv_init();
  dma_buf[0] = (uint16_t *)heap_caps_malloc(LVGL_DMA_BUFF_LEN, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  dma_buf[1] = (uint16_t *)heap_caps_malloc(LVGL_DMA_BUFF_LEN, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  lv_color_t *b1 = (lv_color_t *)heap_caps_malloc(LVGL_FULL_BUFF_LEN, MALLOC_CAP_SPIRAM);
  lv_color_t *b2 = (lv_color_t *)heap_caps_malloc(LVGL_FULL_BUFF_LEN, MALLOC_CAP_SPIRAM);
  assert(dma_buf[0] && dma_buf[1] && b1 && b2);

  static lv_disp_draw_buf_t draw_buf;
  static lv_disp_drv_t disp_drv;
  lv_disp_draw_buf_init(&draw_buf, b1, b2, SCREEN_W * SCREEN_H);
  lv_disp_drv_init(&disp_drv);
  disp_drv.hor_res = SCREEN_W;
  disp_drv.ver_res = SCREEN_H;
  disp_drv.flush_cb = flush_cb;
  disp_drv.draw_buf = &draw_buf;
  disp_drv.full_refresh = 1;  // the rotation needs whole frames
  disp_drv.user_data = panel;
  lv_disp_drv_register(&disp_drv);

  const esp_timer_create_args_t targs = {.callback = &tick, .name = "lvgl_tick"};
  esp_timer_handle_t t = NULL;
  ESP_ERROR_CHECK(esp_timer_create(&targs, &t));
  ESP_ERROR_CHECK(esp_timer_start_periodic(t, TICK_MS * 1000));

  static lv_indev_drv_t indev;
  lv_indev_drv_init(&indev);
  indev.type = LV_INDEV_TYPE_POINTER;
  indev.read_cb = touch_cb;
  lv_indev_drv_register(&indev);

  lvgl_mux = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(lvgl_task, "lvgl", 8192, NULL, 4, NULL, 0);
}

void display_set_flipped(bool f) {
  if (f == flipped) return;
  flipped = f;
  if (display_lock(-1)) {
    lv_obj_invalidate(lv_scr_act());
    display_unlock();
  }
}

bool display_flipped(void) { return flipped; }

// QMI8658 accelerometer registers: 0x00 WHO_AM_I (0x05), 0x02 CTRL1, 0x03 CTRL2, 0x08 CTRL7, 0x35 AX_L.
// QMI8658 accelerometer (on the shared I2C bus) for auto-rotate.
bool imu_init(void) {
  uint8_t who = 0;
  if (i2c_read_buff(imu_dev_handle, 0x00, &who, 1) != ESP_OK || who != 0x05) return false;
  uint8_t v = 0x40;  // CTRL1: register auto-increment, little endian
  i2c_write_buff(imu_dev_handle, 0x02, &v, 1);
  v = 0x16;  // CTRL2: +-4 g, slow output rate
  i2c_write_buff(imu_dev_handle, 0x03, &v, 1);
  v = 0x01;  // CTRL7: accelerometer on
  i2c_write_buff(imu_dev_handle, 0x08, &v, 1);
  return true;
}

bool imu_accel(int16_t *x, int16_t *y, int16_t *z) {
  uint8_t b[6];
  if (i2c_read_buff(imu_dev_handle, 0x35, b, 6) != ESP_OK) return false;
  *x = (int16_t)(b[0] | (b[1] << 8));
  *y = (int16_t)(b[2] | (b[3] << 8));
  *z = (int16_t)(b[4] | (b[5] << 8));
  return true;
}
