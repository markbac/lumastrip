# Architecture

The [C4 model](https://c4model.com/) from the outside in: who uses it and what
it talks to (context), the running parts (containers), and the parts of the
firmware (components).
Boxes use the usual C4 colours: dark blue for people, blue for this system and
its parts, grey for things outside it.

## Level 1: system context

```mermaid
flowchart TB
    family(["<span style='color:#fff'><b>Family</b><br/><i>[Person]</i><br/>Glance at the weather, boost the heating,<br/>charge the car, switch lights</span>"]):::person
    strip["<span style='color:#fff'><b>LumaStrip</b><br/><i>[Software system]</i><br/>ESP32-S3 touch strip<br/>on a desk or shelf</span>"]:::system
    board["<span style='color:#fff'><b>LumaBoard</b><br/><i>[Software system]</i><br/>Home wall-board server:<br/>gathers, decides and formats</span>"]:::system
    ntp["<span style='color:#fff'><b>NTP pool</b><br/><i>[External]</i><br/>Time</span>"]:::ext
    station["<span style='color:#fff'><b>Weather Station</b><br/><i>[External]</i><br/>Tempest station +<br/>corrected forecast</span>"]:::ext
    ha["<span style='color:#fff'><b>Home Assistant</b><br/><i>[External]</i><br/>Thermostat, boost<br/>helpers, lights</span>"]:::ext
    charger["<span style='color:#fff'><b>Car charger</b><br/><i>[External]</i><br/>Ohme smart charger<br/>and car profiles</span>"]:::ext
    om["<span style='color:#fff'><b>Open-Meteo</b><br/><i>[External]</i><br/>Pressure, 850 hPa temperature,<br/>humidity and wind on a grid</span>"]:::ext
    rv["<span style='color:#fff'><b>RainViewer</b><br/><i>[External]</i><br/>Rain radar tiles</span>"]:::ext
    family -- "Looks, swipes, taps" --> strip
    strip -- "JSON over HTTP (LAN)" --> board
    strip -- "Time (SNTP)" --> ntp
    board -- "Now and forecast<br/>(HTTP)" --> station
    board -- "States, services<br/>(REST + token)" --> ha
    board -- "Status, max charge" --> charger
    board -- "Forecast grid<br/>(HTTPS)" --> om
    board -- "Radar tiles<br/>(HTTPS)" --> rv
    classDef person fill:#08427b,stroke:#052e56,color:#fff
    classDef system fill:#1168bd,stroke:#0b4884,color:#fff
    classDef ext fill:#8a8a8a,stroke:#6b6b6b,color:#fff
    classDef cont fill:#438dd5,stroke:#2e6295,color:#fff
    classDef comp fill:#85bbf0,stroke:#5d82a8,color:#000
    classDef boundary fill:none,stroke:#888,stroke-dasharray:6 4
```

The strip only ever talks to LumaBoard (and NTP). It holds no tokens or
passwords for anything else: Home Assistant and the charger are reached
through LumaBoard, which decides what the strip may do.

## Level 2: containers

```mermaid
flowchart LR
    family(["<span style='color:#fff'><b>Family</b><br/><i>[Person]</i></span>"]):::person
    subgraph home["Home network"]
        fw["<span style='color:#fff'><b>LumaStrip firmware</b><br/><i>[Container: C++, Arduino ESP32 3.3, LVGL 8.4]</i><br/>Draws six pages, sends button presses</span>"]:::cont
        api["<span style='color:#fff'><b>LumaBoard server</b><br/><i>[Container: Python 3.12 stdlib HTTP, Docker]</i><br/>/api/strip, /api/strip/map, /api/strip/anim,<br/>/api/car, /api/heating, /api/lights</span>"]:::cont
        cfg[("<span style='color:#fff'><b>LumaBoard config</b><br/><i>[JSON file]</i><br/>Units, schedule, station URL,<br/>HA token, chosen lights</span>")]:::cont
        ws["<span style='color:#fff'><b>Weather Station</b><br/><i>[Container: web app]</i><br/>/api/now, /api/forecast</span>"]:::cont
    end
    subgraph outside["Outside services"]
        direction TB
        ha["<span style='color:#fff'><b>Home Assistant</b></span>"]:::ext
        charger["<span style='color:#fff'><b>Car charger</b></span>"]:::ext
        om["<span style='color:#fff'><b>Open-Meteo</b></span>"]:::ext
        rv["<span style='color:#fff'><b>RainViewer</b></span>"]:::ext
    end
    family -- "Touch" --> fw
    fw -- "GET every 60 s / 2 / 10 / 30 min;<br/>POST on a button (HTTP JSON)" --> api
    api -- "Reads" --> cfg
    api -- "GET, cached 20 s / 5 min" --> ws
    api -- "states" --> ha
    api -- "status" --> charger
    api -- "grid" --> om
    api -- "radar" --> rv
    classDef person fill:#08427b,stroke:#052e56,color:#fff
    classDef system fill:#1168bd,stroke:#0b4884,color:#fff
    classDef ext fill:#8a8a8a,stroke:#6b6b6b,color:#fff
    classDef cont fill:#438dd5,stroke:#2e6295,color:#fff
    classDef comp fill:#85bbf0,stroke:#5d82a8,color:#000
    classDef boundary fill:none,stroke:#888,stroke-dasharray:6 4
    class home,outside boundary
```

| Container | Code | Runs on |
|---|---|---|
| LumaStrip firmware | this repo | the ESP32-S3 |
| LumaBoard server | `strip.py`, `isobars.py`, `radar.py`, `home.py`, `car.py` in LumaBoard | the home server, in Docker |
| Weather Station | its own repo | the home server |

## Level 3: firmware components

```mermaid
flowchart TB
    api["<span style='color:#fff'><b>LumaBoard server</b><br/><i>[Container]</i></span>"]:::ext
    subgraph fwb["Firmware"]
        main["<b>main.cpp</b><br/><i>[Arduino loop, core 1]</i><br/>Wi-Fi, fetch + parse, timers, actions,<br/>backlight, auto-rotate, BOOT reset"]:::comp
        ui["<b>ui.cpp</b><br/><i>[LVGL]</i><br/>Page loop and swipes, Now and Forecast<br/>pages, toast, action queue"]:::comp
        map["<b>ui_map.cpp</b><br/><i>[LVGL canvas]</i><br/>Map painter, forecast player,<br/>fronts, pressure panel"]:::comp
        home["<b>ui_home.cpp</b><br/><i>[LVGL]</i><br/>Car, Heating and Lights pages"]:::comp
        shapes["<b>car_shapes.h</b><br/><i>[Generated]</i><br/>Traced car profiles"]:::comp
        disp["<b>display.c</b><br/><i>[ESP-IDF, LVGL task, core 0]</i><br/>Panel, rotation, touch,<br/>backlight, accelerometer"]:::comp
        brd["<b>board/</b><br/><i>[Waveshare / Espressif]</i><br/>AXS15231B, TCA9554, I2C drivers"]:::comp
    end
    main -- "HTTP JSON" --> api
    main -- "ui_update, ui_car, ui_heat, ui_lights,<br/>ui_map, ui_map_anim (under display_lock)" --> ui
    ui -. "ui_take_action" .-> main
    ui -- "builds" --> map
    ui -- "builds" --> home
    home -- "draws" --> shapes
    main -- "display_lock, backlight,<br/>imu, flip" --> disp
    disp -- "panel and touch I/O" --> brd
    classDef person fill:#08427b,stroke:#052e56,color:#fff
    classDef system fill:#1168bd,stroke:#0b4884,color:#fff
    classDef ext fill:#8a8a8a,stroke:#6b6b6b,color:#fff
    classDef cont fill:#438dd5,stroke:#2e6295,color:#fff
    classDef comp fill:#85bbf0,stroke:#5d82a8,color:#000
    classDef boundary fill:none,stroke:#888,stroke-dasharray:6 4
    class fwb boundary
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
