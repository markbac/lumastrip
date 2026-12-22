# Architecture

The [C4 model](https://c4model.com/) from the outside in: who uses it and what
it talks to (context), the running parts (containers), and the parts of the
firmware (components).

## Level 1: system context

```mermaid
C4Context
    title LumaStrip: system context
    Person(family, "Family", "Glance at the weather, boost the heating, charge the car, switch lights")
    System(strip, "LumaStrip", "ESP32-S3 touch strip on a desk or shelf")
    System(board, "LumaBoard", "Home wall-board server: gathers, decides and formats")
    System_Ext(station, "Weather Station", "Tempest station + corrected forecast")
    System_Ext(ha, "Home Assistant", "Thermostat, boost helpers, lights")
    System_Ext(charger, "Car charger", "Ohme smart charger and car profiles")
    System_Ext(om, "Open-Meteo", "Pressure, 850 hPa temperature, humidity and wind on a grid")
    System_Ext(rv, "RainViewer", "Rain radar tiles")
    System_Ext(ntp, "NTP pool", "Time")
    Rel(family, strip, "Looks, swipes, taps")
    Rel(strip, board, "JSON over HTTP", "LAN")
    Rel(strip, ntp, "Time", "SNTP")
    Rel(board, station, "Now and forecast", "HTTP")
    Rel(board, ha, "States, services", "REST + token")
    Rel(board, charger, "Status, max charge")
    Rel(board, om, "Forecast grid", "HTTPS")
    Rel(board, rv, "Radar tiles", "HTTPS")
    UpdateLayoutConfig($c4ShapeInRow="4", $c4BoundaryInRow="1")
```

The strip only ever talks to LumaBoard (and NTP). It holds no tokens or
passwords for anything else: Home Assistant and the charger are reached
through LumaBoard, which decides what the strip may do.

## Level 2: containers

```mermaid
C4Container
    title LumaStrip: containers
    Person(family, "Family")
    System_Boundary(home, "Home network") {
        Container(fw, "LumaStrip firmware", "C++, Arduino ESP32 3.3, LVGL 8.4", "Draws six pages, sends button presses")
        Container(api, "LumaBoard server", "Python 3.12 stdlib HTTP, Docker", "/api/strip, /api/strip/map, /api/strip/anim, /api/car, /api/heating, /api/lights")
        ContainerDb(cfg, "LumaBoard config", "JSON file", "Units, schedule, station URL, HA token, chosen lights")
        Container(ws, "Weather Station", "Web app", "/api/now, /api/forecast")
    }
    System_Ext(ha, "Home Assistant")
    System_Ext(charger, "Car charger")
    System_Ext(om, "Open-Meteo")
    System_Ext(rv, "RainViewer")
    Rel(family, fw, "Touch")
    Rel(fw, api, "GET every 60 s / 2 min / 10 min / 30 min; POST on a button", "HTTP JSON")
    Rel(api, cfg, "Reads")
    Rel(api, ws, "GET, cached 20 s / 5 min")
    Rel(api, ha, "GET states, POST services")
    Rel(api, charger, "Status, switch mode")
    Rel(api, om, "Grid every 3 h")
    Rel(api, rv, "Latest frame, cached 5 min")
    UpdateLayoutConfig($c4ShapeInRow="3", $c4BoundaryInRow="1")
```

| Container | Code | Runs on |
|---|---|---|
| LumaStrip firmware | this repo | the ESP32-S3 |
| LumaBoard server | `strip.py`, `isobars.py`, `radar.py`, `home.py`, `car.py` in LumaBoard | the home server, in Docker |
| Weather Station | its own repo | the home server |

## Level 3: firmware components

```mermaid
C4Component
    title LumaStrip firmware: components
    Container_Boundary(fw, "Firmware") {
        Component(main, "main.cpp", "Arduino loop, core 1", "Wi-Fi, fetch + parse, timers, actions, backlight, auto-rotate, BOOT reset")
        Component(ui, "ui.cpp", "LVGL", "Page loop and swipes, Now and Forecast pages, toast, action queue")
        Component(map, "ui_map.cpp", "LVGL canvas", "Map painter, forecast player, fronts, pressure panel")
        Component(home, "ui_home.cpp", "LVGL", "Car, Heating and Lights pages")
        Component(shapes, "car_shapes.h", "Generated", "Traced car profiles")
        Component(disp, "display.c", "ESP-IDF, LVGL task, core 0", "Panel, rotation, touch, backlight, accelerometer")
        Component(board, "board/", "Waveshare/Espressif", "AXS15231B, TCA9554, I2C drivers")
    }
    Container_Ext(api, "LumaBoard server")
    Rel(main, api, "HTTP JSON")
    Rel(main, ui, "ui_update, ui_car, ui_heat, ui_lights, ui_map, ui_map_anim (under display_lock)")
    Rel(ui, main, "ui_take_action")
    Rel(ui, map, "builds")
    Rel(ui, home, "builds")
    Rel(home, shapes, "draws")
    Rel(main, disp, "display_lock, backlight, imu, flip")
    Rel(disp, board, "panel and touch I/O")
    UpdateLayoutConfig($c4ShapeInRow="3", $c4BoundaryInRow="1")
```

## Why the work is on the server

- LumaBoard already knows the home's units, night schedule, Home Assistant
  token and charger login, so none of that is on the device.
- Heavy sums (contours, fronts, radar decoding, coastline projection) are
  done once in Python and sent as ready-to-draw pixels. The ESP32 only fills
  runs and draws lines.
- Most changes need no reflash, and the server side has unit tests.
- Large upstream replies (the forecast is hundreds of hours) are cached and cut
  down; the strip gets only what it draws.

## Polling

| Call | How often | Size |
|---|---|---|
| `GET /api/strip` | 60 s (15 s after a failure) | about 3 KB |
| `GET /api/car`, `/api/heating`, `/api/lights` | every other `/api/strip` (about 2 min), and after a button | under 1 KB each |
| `GET /api/strip/map` | at start, then every 10 min (1 min after a failure) | about 30 KB |
| `GET /api/strip/anim` | at start, then every 30 min | about 200 KB |
| `POST /api/car/max-charge`, `/api/heating/boost`, `/api/lights/set` | on a button | tiny |
