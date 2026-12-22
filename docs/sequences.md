# Sequences

## Start-up

```mermaid
sequenceDiagram
    participant FW as Firmware
    participant D as display.c
    participant W as Wi-Fi
    participant N as NTP
    participant B as LumaBoard
    FW->>D: display_init(): expander, panel reset, LVGL, task on core 0
    FW->>D: imu_init(), backlight on
    FW->>FW: ui_init(): six pages, status box "Starting"
    FW->>W: WiFiManager autoConnect (setup page if none saved)
    W-->>FW: connected
    FW->>N: configTzTime(Europe/London)
    FW->>B: GET /api/strip
    B-->>FW: weather, screen schedule
    FW->>D: ui_update(), hide status box
    FW->>B: GET /api/car, /api/heating, /api/lights
    FW->>B: GET /api/strip/map
    FW->>B: GET /api/strip/anim
```

## The fetch cycle

```mermaid
sequenceDiagram
    loop every 60 s (15 s after a failure)
        participant L as loop()
        participant B as LumaBoard
        participant S as Weather Station
        L->>B: GET /api/strip
        B->>S: GET /api/now (cached 20 s)
        B->>S: GET /api/forecast (cached 5 min)
        B-->>L: one small reply in the board's units
        L->>L: parse into StripData
        L->>L: display_lock(), ui_update(), display_unlock()
        opt every other time
            L->>B: GET /api/car, /api/heating, /api/lights
        end
    end
```

## A button: heating boost

```mermaid
sequenceDiagram
    actor You
    participant UI as ui_home.cpp (LVGL task)
    participant L as loop()
    participant B as LumaBoard
    participant HA as Home Assistant
    You->>UI: tap Boost (21.0°, 1h)
    UI->>UI: ui_queue(ACT_BOOST, 21.0, 60)
    L->>UI: ui_take_action()
    L->>UI: ui_busy(): "Working..."
    L->>B: POST /api/heating/boost {"on":true,"temp":21,"minutes":60}
    B->>B: trusted LAN client? heating set up?
    B->>HA: save old set point, set 21°, start timer
    HA-->>B: ok
    B-->>L: {"ok":true,"message":"Boosting to 21° until 19:30"}
    L->>UI: ui_toast(message)
    L->>B: GET /api/heating
    B-->>L: boost on, ends 19:30
    L->>UI: ui_heat()
```

The Car (`POST /api/car/max-charge`) and Lights (`POST /api/lights/set`)
buttons work the same way. A light button changes on screen straight away and
then waits for Home Assistant.

## The map

```mermaid
sequenceDiagram
    participant L as loop()
    participant B as LumaBoard
    participant OM as Open-Meteo
    participant RV as RainViewer
    participant P as Map player (LVGL timer)
    L->>B: GET /api/strip/map (every 10 min)
    B->>OM: grid of pressure + 850 hPa fields (every 3 h)
    B->>RV: latest radar frame, zoom-7 tiles (every 5 min)
    B-->>L: land runs, coast, rain runs, isobars/fronts now, home
    L->>P: ui_map()
    L->>B: GET /api/strip/anim (every 30 min)
    B-->>L: 97 half-hour frames: isobars, highs/lows, fronts
    L->>P: ui_map_anim()
    loop while the Pressure page is on screen
        P->>P: paint frame into the canvas (now 4 s, then 0.4 s each)
    end
```

## Auto-rotate

```mermaid
sequenceDiagram
    participant L as loop()
    participant I as QMI8658
    participant D as display.c
    loop every 200 ms
        L->>I: read accelerometer
        alt lying flat or moving
            L->>L: ignore
        else gravity reversed along the long side
            L->>L: count up to 1 s
            L->>D: display_set_flipped(true/false)
            D->>D: flush uses 180° mapping, touch mirrored
        end
    end
```
