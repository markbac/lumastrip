// Pins and addresses for the Waveshare ESP32-S3-Touch-LCD-3.49 **V2** (Rev1.1 on the PCB, "V2" on the case).
// From Waveshare's V2 examples (Apache-2.0). The V1 board swaps LCD_RST/LCD_TE and LCD_BL/EXIO_INT.
#ifndef USER_CONFIG_H
#define USER_CONFIG_H

#include "driver/gpio.h"

#define LCD_HOST SPI3_HOST

// Touch controller has its own I2C bus; RTC, IMU and the TCA9554 expander share the other.
#define Touch_SCL_NUM (GPIO_NUM_18)
#define Touch_SDA_NUM (GPIO_NUM_17)
#define ESP_SCL_NUM (GPIO_NUM_48)
#define ESP_SDA_NUM (GPIO_NUM_47)

#define EXAMPLE_PIN_NUM_LCD_CS    (GPIO_NUM_9)
#define EXAMPLE_PIN_NUM_LCD_PCLK  (GPIO_NUM_10)
#define EXAMPLE_PIN_NUM_LCD_DATA0 (GPIO_NUM_11)
#define EXAMPLE_PIN_NUM_LCD_DATA1 (GPIO_NUM_12)
#define EXAMPLE_PIN_NUM_LCD_DATA2 (GPIO_NUM_13)
#define EXAMPLE_PIN_NUM_LCD_DATA3 (GPIO_NUM_14)
#define EXAMPLE_PIN_NUM_BK_LIGHT  (GPIO_NUM_42)  // PWM, low = bright

// TCA9554 expander outputs
#define EXIO_BL_EN   (1ULL << 1)
#define EXIO_LCD_RST (1ULL << 5)
#define EXIO_TP_INT  (1ULL << 0)

#define I2C_TOUCH_ADDR   0x3b
#define EXAMPLE_RTC_ADDR 0x51
#define EXAMPLE_IMU_ADDR 0x6b

// The panel is 172x640 portrait; we draw 640x172 landscape and rotate in software.
#define LCD_NOROT_HRES 172
#define LCD_NOROT_VRES 640
#define SCREEN_W 640
#define SCREEN_H 172
#define LVGL_DMA_BUFF_LEN (LCD_NOROT_HRES * 64 * 2)
#define LVGL_FULL_BUFF_LEN (SCREEN_W * SCREEN_H * 2)

#endif
