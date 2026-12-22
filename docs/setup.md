# Build, flash and Wi-Fi

## Build and flash

You need [PlatformIO](https://platformio.org/) (`pip install platformio`). It
downloads the ESP32 Arduino core 3.3 and the libraries (LVGL 8.4,
ArduinoJson 7, WiFiManager) the first time.

1. Copy `include/local_config.example.h` to `include/local_config.h` and set
   `DEFAULT_SERVER` to your LumaBoard address. The file is gitignored.
2. Build:

    ```powershell
    pio run
    ```

3. Flash (the board shows up as a USB serial port, `COMx` on Windows,
   `/dev/ttyACM0` on Linux):

    ```powershell
    pio run -t upload --upload-port COMx
    ```

4. Watch the log if you like:

    ```powershell
    pio device monitor -p COMx
    ```

!!! tip "Upload can't open the port"
    Close anything else holding it: some UPS and modem tools open every COM
    port. If it still won't connect, hold **BOOT**, tap **RESET**, let go of
    BOOT and upload again.

## First start: Wi-Fi

No Wi-Fi passwords are in the code.

1. On first start the screen says **Wi-Fi setup**.
2. On a phone, join the network **LumaStrip-setup**. A page opens (or browse
   to http://192.168.4.1); choose **Configure WiFi**.
3. Pick the home network, type its password, check the **LumaBoard address**,
   and save. The strip restarts and connects.

The ESP32 keeps these in its own flash. **Hold BOOT for 5 seconds** to forget
them and run the setup again.

```mermaid
sequenceDiagram
    actor You
    participant Phone
    participant Strip as LumaStrip
    participant Router as Home Wi-Fi
    Strip->>Strip: no saved network
    Strip->>Phone: open access point "LumaStrip-setup"
    You->>Phone: join it, open the setup page
    Phone->>Strip: network, password, LumaBoard address
    Strip->>Strip: save to flash, restart
    Strip->>Router: connect
    Router-->>Strip: IP address
    Strip->>Strip: fetch from LumaBoard, show Now
```

## LumaBoard side

The strip needs a LumaBoard that has the strip endpoints (`strip.py`,
`isobars.py`, `radar.py`). In LumaBoard's settings:

| Setting | For |
|---|---|
| Weather Station address | Now, Forecast, pressure history |
| Weather latitude/longitude | Home marker on the map |
| Display schedule | When the strip's screen is dark |
| Car selector | Car page |
| Home Assistant address and token, Heating section | Heating page |
| `lights.enabled` and `lights.entities` | Lights page (up to 6 Home Assistant `light.` or `switch.` entities, each with an optional label) |

The strip's address must count as a trusted LAN client in LumaBoard for the
buttons (POST requests) to work.
