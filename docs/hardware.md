# Hardware

**Waveshare ESP32-S3-Touch-LCD-3.49 V2** ("Rev1.1" on the board or "V2" on the
case): ESP32-S3 with 16 MB flash and 8 MB PSRAM, a 172 × 640 AXS15231B panel
with built-in touch, a QMI8658 motion sensor, a PCF85063 clock, a TCA9554 IO
expander and USB-C.

## Block diagram

```mermaid
flowchart LR
    subgraph Board["ESP32-S3-Touch-LCD-3.49 V2"]
        USB["USB-C<br/>power + serial"]
        BOOT["BOOT button<br/>GPIO0"]
        MCU["<b>ESP32-S3</b><br/>16 MB flash, 8 MB PSRAM<br/>Wi-Fi 2.4 GHz"]
        LCD["AXS15231B panel<br/>172 x 640"]
        TP["AXS15231B touch<br/>I2C 0x3B"]
        IMU["QMI8658<br/>accelerometer, I2C 0x6B"]
        RTC["PCF85063 clock<br/>I2C 0x51 (unused)"]
        EXP["TCA9554<br/>IO expander"]
        BL["Backlight"]
    end
    USB --- MCU
    BOOT --> MCU
    MCU <-- "QSPI 40 MHz: CS 9, CLK 10, D0-D3 11-14<br/>TE 21 back to the ESP32" --> LCD
    MCU -- "I2C1: SDA 17, SCL 18" --- TP
    MCU -- "I2C0: SDA 47, SCL 48" --- IMU
    MCU -- "I2C0" --- RTC
    MCU -- "I2C0" --- EXP
    EXP -- "EXIO5 LCD reset" --> LCD
    EXP -- "EXIO1 BL_EN" --> BL
    MCU -- "GPIO42 PWM (active low)" --> BL
```

## Pins (V2)

| Signal | Pin |
|---|---|
| LCD QSPI CS, CLK | GPIO9, GPIO10 |
| LCD QSPI D0–D3 | GPIO11–14 |
| LCD TE (tearing) | GPIO21 |
| LCD reset | expander EXIO5 |
| Backlight enable | expander EXIO1 |
| Backlight brightness | GPIO42, PWM 50 kHz, active low |
| Touch I2C (bus 1) | SDA GPIO17, SCL GPIO18, address 0x3B |
| System I2C (bus 0) | SDA GPIO47, SCL GPIO48: IMU 0x6B, RTC 0x51, expander |
| BOOT button | GPIO0 (hold 5 s to forget Wi-Fi) |

All of these are in `include/user_config.h`.

!!! warning "V1 boards"
    The V1 board has the backlight and LCD reset on different pins and stays
    dark with this firmware. Its pins are listed in a comment in
    `include/user_config.h`.

## Memory use

| What | Where | Size |
|---|---|---|
| Two 640 × 172 LVGL frames | PSRAM | 2 × 220 KB |
| Map canvas (392 × 172) | PSRAM | 135 KB |
| Map layers and now | PSRAM | about 60 KB |
| 97 forecast frames | PSRAM | about 770 KB |
| Two DMA chunks for the panel | internal RAM | 2 × 22 KB |
| Big JSON replies while parsing | PSRAM (own allocator) | up to about 1 MB |
