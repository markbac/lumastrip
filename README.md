# LumaStrip

A long, thin weather display for the desk or a shelf. It runs on a Waveshare
**ESP32-S3-Touch-LCD-3.49 V2** (a 640×172 colour touchscreen) and shows what
the home's Tempest weather station and its forecast say. It gets the data from
[LumaBoard](https://github.com/markbac/lumaboard), the family wall board.

| Page | What it shows |
|---|---|
| **Now** | Weather picture, temperature, feels-like, high/low, rain, sun, UV, humidity, pressure trend, gusts, wind compass |
| **Forecast** | The weather station's top message, the next 12 hours, 4 days |
| **Pressure** | Isobar map around home with rain radar, then a 48-hour forecast that plays by itself with estimated fronts; pressure now and its trend |
| **Car** | The plugged-in car in its own shape and colour, charging state, **Charge now** / **Back to smart** |
| **Heating** | Indoor temperature, thermostat, **Boost** with a chosen temperature and length, **Cancel** |
| **Lights** | Big on/off buttons for lights chosen in LumaBoard |

Swipe left or right to go round the pages in either direction; they also move
on every 15 seconds unless the screen was touched in the last minute. It flips
itself when stood upside down and follows LumaBoard's night schedule (a tap
wakes it).

**Full documentation, with architecture (C4), sequence and hardware diagrams,
the API reference and the Doxygen code reference:
<https://markbac.github.io/lumastrip/>** (source in [docs/](docs/)).

## Hardware

- Waveshare ESP32-S3-Touch-LCD-3.49 **V2**: "Rev1.1" on the board or "V2" on
  the case. ESP32-S3, 16 MB flash, 8 MB PSRAM, AXS15231B panel and touch,
  QMI8658 motion sensor, TCA9554 IO expander.
- The V1 board has its backlight and LCD reset on different pins and stays
  dark with this firmware. Its pins are in `include/user_config.h`'s comment.
- USB-C for power and flashing. It shows up as a USB serial port (COMx on
  Windows, /dev/ttyACM0 on Linux).

## Build and flash

You need [PlatformIO](https://platformio.org/) (`pip install platformio`).
It downloads the ESP32 Arduino core 3.3 and the libraries the first time.

```powershell
pio run
```

```powershell
pio run -t upload --upload-port COMx
```

```powershell
pio device monitor -p COMx
```

If the upload can't open the port, close anything else using it (some UPS and
modem tools hold every COM port open). If it still won't connect, hold
BOOT, tap RESET, let go of BOOT, then upload again.

## First start: Wi-Fi

No passwords are in this code. On first start the screen says *Wi-Fi setup*:

1. On a phone, join the Wi-Fi network **LumaStrip-setup**.
2. A page opens (or browse to http://192.168.4.1). Choose *Configure WiFi*.
3. Pick the home network, type its password, check the **LumaBoard address**
   and save. The address shown is `DEFAULT_SERVER`: set your own in
   `include/local_config.h` (copy `local_config.example.h`; it is gitignored)
   so you don't have to type it.

The ESP32 keeps these in its own flash and reconnects on every start.
**Hold BOOT for 5 seconds** to forget them and run the setup again.

## LumaBoard side

The strip reads `GET /api/strip`, `/api/strip/map`, `/api/strip/anim`,
`/api/car`, `/api/heating` and `/api/lights`, and posts button presses to
`/api/car/max-charge`, `/api/heating/boost` and `/api/lights/set`. Every field
is in [docs/api.md](docs/api.md).

## Docs

```powershell
pip install mkdocs-material
```

```powershell
mkdocs serve
```

```powershell
doxygen Doxyfile
```

The site builds into `site/` and the code reference into `build/doxygen/html`
(neither is committed); GitHub Actions publishes both on every push to `main`.

## Licence

Own code: MIT. The files in `src/board/` and the display set-up in
`src/display.c` come from Waveshare's examples and Espressif's components,
under the Apache License 2.0; see [NOTICE](NOTICE). Map data: Natural Earth
(public domain), RainViewer radar, Open-Meteo forecasts (all through
LumaBoard).
