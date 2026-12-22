# LumaStrip

A long, thin weather display for the desk or a shelf. It runs on a Waveshare
**ESP32-S3-Touch-LCD-3.49 V2** (a 640×172 colour touchscreen) and shows what
the home's Tempest weather station and its forecast say. It gets the data from
[LumaBoard](https://github.com/markbac/lumaboard), the family wall board.

| Page | What it shows |
|---|---|
| **Now** | Weather picture (moon after dark), temperature, feels-like, today's high and low, rain today (or lightning), sunrise/sunset and UV, humidity, pressure and its trend, top gust today, and a wind compass with speed, gust and direction |
| **Forecast** | The Weather Station's most important message (scrolling), the next 12 hours as a temperature line over rain bars, and 4 days of pictures, highs/lows, rain and gusts |

The pages change every 15 seconds; swipe to change them yourself (it then
waits a minute before changing again). It flips itself when stood upside down.
The screen follows LumaBoard's night schedule (Settings > Display on the
board); a tap wakes it for a few minutes.

Car charging and energy pages are planned next (see
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#adding-a-page)).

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

The strip reads one endpoint, `GET /api/strip`, about 1.6 KB of JSON. It is in
LumaBoard's `strip.py`, which reads the Weather Station's `/api/now` and
`/api/forecast` (the forecast corrected with the station's own history) and
converts everything to the board's units. Every field is described in
[docs/API.md](docs/API.md); how the parts fit together is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Code documentation

The source has Doxygen comments. To make the HTML pages:

```powershell
doxygen Doxyfile
```

They go in `docs/html/` (not committed).

## Licence

Own code: MIT. The files in `src/board/` and the display set-up in
`src/display.c` come from Waveshare's examples and Espressif's components,
under the Apache License 2.0; see [NOTICE](NOTICE).
