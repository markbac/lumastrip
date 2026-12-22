# LumaStrip architecture

## The big picture

```
 Tempest station --UDP--> Weather Station --/api/now, /api/forecast--> LumaBoard (strip.py)
 Open-Meteo models ------^                                                |
                                                                          | GET /api/strip, every 60 s
                                    NTP pool --time--> LumaStrip (ESP32-S3) <--+
```

The ESP32 does as little as possible: it fetches one small JSON reply, draws
it, and keeps the clock. All the deciding (which numbers, which units, which
message matters most, when the screen should be dark) happens on the home server in
LumaBoard, where it is easy to change and test. Most changes to what is shown
need no reflash.

Why LumaBoard and not the Weather Station directly?

- LumaBoard already knows the home's units (mph, °C) and the night schedule.
- The next pages (car charging, energy, bins) use data LumaBoard already
  collects from the car selector, Wattson and Home Assistant.
- The forecast reply is large (hundreds of hours, history rows); LumaBoard
  caches it for 5 minutes and sends the strip only 12 hours and 4 days.

## Firmware layout

```
include/
  user_config.h   pins and I2C addresses (V2 board)
  lv_conf.h       LVGL 8 settings (fonts 12-48, dark theme, malloc memory)
src/
  main.cpp        Wi-Fi, fetch, parse, timers, backlight, auto-rotate, BOOT reset
  ui.h / ui.cpp   the two pages, weather pictures, compass and chart drawing
  display.h / .c  panel, rotation, touch, backlight, accelerometer, LVGL task
  board/          Waveshare/Espressif drivers: AXS15231B panel, TCA9554, I2C
```

### Tasks and locking

| Runs in | What |
|---|---|
| LVGL task (core 0, `display.c`) | `lv_timer_handler()`: redraws, animations, reading touch |
| Arduino `loop()` (core 1, `main.cpp`) | HTTP fetch, clock, page timer, accelerometer, backlight, BOOT button |
| esp_timer | LVGL's 5 ms tick |

LVGL is not thread-safe, so `loop()` changes LVGL objects only while holding
`display_lock()`. The touch callback runs inside the LVGL task and only sets
two variables (`last_touch_ms`, `touch_pending`) that `loop()` reads.

### Drawing and rotation

The panel is 172×640 portrait. LVGL renders a 640×172 landscape frame into a
PSRAM buffer (`full_refresh`, double-buffered). `flush_cb()` rotates the whole
frame into a second PSRAM buffer, then sends it in ten 64-row chunks through a
small DMA buffer over 40 MHz QSPI. Rotating needs whole frames, which is why
partial refresh is off. A frame takes about 30 ms, so a once-a-second clock
update is cheap.

**Auto-rotate** reads the QMI8658 accelerometer every 200 ms. When gravity
along the screen's height has pointed the other way for a steady second, it
sets `flipped`. `flush_cb()` then uses the 180° mapping and `touch_cb()`
mirrors touch to match. Readings while the board lies flat (gravity on Z) or
is mid-turn are ignored. Portrait (standing on an end) is not supported: the
pages are laid out for landscape.

Weather pictures, the compass and the 12-hour chart are LVGL draw calls in
`LV_EVENT_DRAW_MAIN` callbacks (circles, lines, polygons), so there are no
image files and they scale to any size.

### Backlight

Lit when any of these holds: LumaBoard says the screen should be on (its
`display` schedule; urgent messages also keep it on), the screen was touched
within `wakeMinutes`, or the board started less than a minute ago. Otherwise
it is switched off through the expander's BL_EN. Brightness is PWM on GPIO42,
active low, 200/255 by default (`bright` in Preferences).

### Failure handling

- No reply yet: a full-screen message says which address it tried.
- A reply fails later: the last data stays up and it retries every 15 s
  instead of 60 s.
- The station quiet for 15 minutes: LumaBoard sends `"now": null`; the Now
  page says "Station quiet" and the forecast still shows.
- Wi-Fi drops: the ESP32's Wi-Fi reconnects by itself; fetches resume.

## The /api/strip reply

The full reference (every field, units, nulls, where each value comes from,
errors and compatibility rules) is in [API.md](API.md).

## Adding a page

1. **LumaBoard**: add the data to `strip.py`'s reply (a new top-level key,
   e.g. `"car"`), with a test in `tests/test_lumaboard.py`. Keep it small and
   already formatted for display.
2. **Firmware**: add the fields to `StripData` (`ui.h`) and read them in
   `parse()` (`main.cpp`).
3. Add a tile in `ui_init()` with a `build_…()` function, fill it in
   `ui_update()`, and let `ui_next_page()` cycle through all tiles.

Planned: **Car** (which car is plugged in, charging kW, kWh and cost added,
next cheap slot, a *Charge now* button through LumaBoard's existing car
endpoint) and **Energy** (house watts, today's cost, time to the cheap rate,
the biggest categories from Wattson).
