# The API LumaStrip uses

LumaStrip reads one endpoint: **`GET /api/strip`** on a
[LumaBoard](https://github.com/markbac/lumaboard) server. It needs nothing
else except NTP for the clock.

| | |
|---|---|
| URL | `{LumaBoard address}/api/strip`, e.g. `http://lumaboard.local:8101/api/strip` |
| Method | `GET`, no parameters, no body |
| Auth | None. LumaBoard serves it to any client, like `/api/weather` and `/api/display`; it holds only weather and the screen schedule, nothing private |
| Reply | `200`, `Content-Type: application/json`, UTF-8, about 1.5–2 KB |
| Polled | Every 60 s; every 15 s after a failure |
| Server code | `strip.py` (`build_strip`, `fetch_strip`) and `strip_data()` in `server.py` |

## Where the data comes from

LumaBoard builds the reply from its Weather Station (`weather.stationUrl` in
LumaBoard's settings):

| Upstream call | Used for | Cached by LumaBoard |
|---|---|---|
| `GET {station}/api/now` | `now`, `note` (from its `insights`) | 20 s |
| `GET {station}/api/forecast` | `hours`, `days`, the `now.icon`/`now.text` for this hour | 5 min |
| LumaBoard's own display settings | `screen` | not cached |
| LumaBoard's general settings | units (`general.tempUnit`, `general.windUnit`) | not cached |

The station sends metres per second and °C. LumaBoard converts to the board's
units, so the strip never converts anything. With no station address set, or
the station not answering, the reply still comes back with `now: null` and
empty `hours`/`days`.

## Example

```json
{
  "v": 1,
  "time": "16:51",
  "units": {"temp": "°C", "wind": "mph"},
  "screen": {"on": true, "wakeMinutes": 5},
  "now": {
    "temp": 5.5, "feels": 5.5, "hi": 7.7, "lo": 3.8,
    "rh": 93, "pres": 1012, "tend": "rising",
    "wind": 0.9, "gust": 2.1, "gustToday": 12.1, "dir": 231, "from": "SW",
    "rain": 0.7, "raining": false, "uv": 0.0, "strikes": 0,
    "rise": "08:26", "set": "15:50",
    "icon": "cloud", "text": "Cloudy", "age": 40
  },
  "hours": [
    {"h": "16", "t": 6.4, "r": 0.0, "p": 0, "i": "cloud", "day": 0},
    {"h": "17", "t": 5.4, "r": 0.0, "p": 0, "i": "clear", "day": 0}
  ],
  "days": [
    {"d": "Today", "hi": 7.7, "lo": 3.8, "r": 1.1, "p": 8, "g": 17.0, "i": "cloud"},
    {"d": "Wed", "hi": 11.3, "lo": 6.0, "r": 0.7, "p": 100, "g": 45.0, "i": "cloud"}
  ],
  "note": "Gusts of 45 mph around 18:00 tomorrow"
}
```

(`hours` has up to 12 entries and `days` up to 4; shortened here.)

## Fields

"Temp" means the board's temperature unit (`units.temp`), "wind" its wind
unit (`units.wind`). A number marked *nullable* is `null` when the station
didn't supply it; the strip shows `--`.

### Top level

| Field | Type | Meaning |
|---|---|---|
| `v` | int | Reply format version, `1`. Fields may be added without a change; a bump means something changed meaning |
| `time` | string `HH:MM` | Server's local time when the reply was made (the strip uses NTP for its clock; this is for debugging) |
| `units.temp` | string | `°C` or `°F` |
| `units.wind` | string | `m/s`, `mph`, `km/h` or `kn` |
| `screen.on` | bool | `true` when LumaBoard's night schedule says screens should be lit (also `true` with the schedule off, and at night while an urgent message is active) |
| `screen.wakeMinutes` | int | How long a touch keeps the screen lit at night |
| `now` | object or `null` | Readings now; `null` if the station hasn't reported for 15 minutes or isn't set up |
| `hours` | array (0–12) | This hour and the next 11 |
| `days` | array (0–4) | Today and the next 3 days |
| `note` | string | The Weather Station's most important message, or `""`. Warnings come before watches, then information. Wind speeds in it are already in the board's unit |

### `now`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `temp` | number, nullable | temp, 1 dp | Air temperature |
| `feels` | number, nullable | temp | Feels-like (wind chill / heat index); the temperature if missing |
| `hi`, `lo` | number, nullable | temp | Highest and lowest so far today |
| `rh` | int | % | Relative humidity |
| `pres` | int | hPa | Station pressure |
| `tend` | string | | Pressure trend over 3 hours: `rising`, `falling`, `steady` or `""` |
| `wind` | number, nullable | wind | 10-minute average wind (latest reading if no average) |
| `gust` | number, nullable | wind | Strongest gust in those 10 minutes |
| `gustToday` | number, nullable | wind | Strongest gust today |
| `dir` | int | degrees | Direction the wind comes **from**, 0 = north, clockwise |
| `from` | string | | The same as compass letters, e.g. `WSW` |
| `rain` | number | mm, 1 dp | Rain since midnight |
| `raining` | bool | | Rain is falling on the gauge now |
| `uv` | number | index | UV index |
| `strikes` | int | | Lightning strikes detected in the last 3 hours |
| `rise`, `set` | string `HH:MM` | local time | Sunrise and sunset today (`""` if unknown) |
| `icon` | string | | Picture (see below). The forecast's picture for this hour, but `rain` while the gauge is wet and `storm` after lightning |
| `text` | string | | Words for the picture, e.g. `Cloudy`, `Raining`, `Thunder nearby` |
| `age` | int | seconds | How old the station's reading is (always ≤ 900, or `now` is null) |

### `hours[]`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `h` | string `HH` | local time | Start of the hour. The first entry is the hour we are in |
| `t` | number, nullable | temp | Forecast temperature, corrected with the station's own history |
| `r` | number | mm | Forecast rain in the hour |
| `p` | int | % | Chance of rain |
| `i` | string | | Picture |
| `day` | int | | `1` in daylight, `0` between sunset and sunrise |

### `days[]`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `d` | string | | `Today`, then `Mon`, `Tue` ... |
| `hi`, `lo` | number, nullable | temp | Forecast high and low |
| `r` | number | mm | Forecast rain for the day |
| `p` | int | % | Chance of rain |
| `g` | number, nullable | wind | Strongest forecast gust (model gust, not scaled to the station) |
| `i` | string | | Picture |

### Picture names

`clear`, `partly`, `cloud`, `drizzle`, `rain`, `snow`, `storm`. The strip
draws an unknown name as nothing, so new names can be added on the server
before the firmware knows them.

## Errors and edge cases

| Situation | What LumaBoard sends | What the strip does |
|---|---|---|
| Weather Station down or not set | `200` with `now: null`, `hours: []`, `days: []`, `note: ""` | Now page: "Station quiet"; empty chart |
| Station alive but forecast failing | `now` filled, `hours`/`days` empty | Now page as normal |
| LumaBoard unreachable or not `200` | — | Before any data: full-screen message with the address and HTTP code. After: keeps the last data, retries every 15 s |
| Reply isn't valid JSON | — | Treated as a failed fetch |

## Compatibility rules

- New fields can be added at any time; the firmware ignores what it doesn't
  read (ArduinoJson only looks up the keys it needs).
- Strings are kept short for fixed-size buffers on the ESP32: `now.text` 23
  characters, `note` 139, picture names 9, day names 5. Longer text is cut.
- Removing or renaming a field, or changing its unit, needs `v` bumped and a
  firmware update.

## Trying it

```powershell
curl.exe -s http://lumaboard.local:8101/api/strip
```
