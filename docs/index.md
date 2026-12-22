# LumaStrip

A long, thin home display for a desk or shelf. It runs on a Waveshare
**ESP32-S3-Touch-LCD-3.49 V2** (a 640 × 172 colour touchscreen) and gets
everything it shows from [LumaBoard](https://github.com/markbac/lumaboard),
the family wall board, over the home network.

| Page | What it shows |
|---|---|
| **Now** | Weather picture, temperature, feels-like, high/low, rain, sunrise/sunset, UV, humidity, pressure trend, top gust, wind compass |
| **Forecast** | The weather station's top message, the next 12 hours (temperature over rain), 4 days |
| **Pressure** | An isobar map around home with rain radar, then a 48-hour forecast that plays by itself with estimated weather fronts; pressure now, its 3-hour change and a 72-hour line |
| **Car** | The plugged-in car drawn in its own shape and colour, charging state and kW, **Charge now** / **Back to smart** |
| **Heating** | Indoor temperature, thermostat, heating state, **Boost** with a chosen temperature and length, **Cancel** |
| **Lights** | Up to six big on/off buttons for lights chosen in LumaBoard |

Swipe left or right to go round the pages in either direction; they also move
on every 15 seconds unless you've touched the screen in the last minute.

```mermaid
flowchart LR
    Now --> Forecast --> Pressure --> Car --> Heating --> Lights --> Now
```

## Where to start

- [The pages](pages.md): what each page shows and what the buttons do.
- [Hardware](hardware.md): the board and how its parts connect.
- [Build, flash and Wi-Fi](setup.md): from a new board to a working strip.
- [Architecture](architecture.md): C4 diagrams of the whole system.
- [API](api.md): every endpoint the strip calls, with examples.
- [Code reference](https://markbac.github.io/lumastrip/reference/): Doxygen pages from the source comments.

## Design in one paragraph

The ESP32 does as little as possible. It fetches small, ready-made JSON replies
from LumaBoard, draws them, keeps the clock and sends button presses back.
All the deciding happens on the home server: which numbers to show and in what
units, the isobars and fronts already worked out in screen pixels, when the
screen should be dark, and which lights may be switched. That makes most
changes possible without reflashing, and keeps all the credentials (Home
Assistant, the car charger) off the device.

## Licence

Own code: MIT. `src/board/` and the display set-up in `src/display.c` come
from Waveshare's examples and Espressif's components under the Apache License
2.0 (see `NOTICE`). The map's land outline is from
[Natural Earth](https://www.naturalearthdata.com/) (public domain); rain radar
is from [RainViewer](https://www.rainviewer.com/); forecasts are from
[Open-Meteo](https://open-meteo.com/).
