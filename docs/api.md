# The API LumaStrip uses

Everything comes from a [LumaBoard](https://github.com/markbac/lumaboard)
server; the strip needs nothing else except NTP for the clock. All replies are
`200` JSON (UTF-8). New fields can appear at any time; the firmware ignores
what it doesn't read.

| Endpoint | Method | Page | Polled | Auth |
|---|---|---|---|---|
| [`/api/strip`](#get-apistrip) | GET | Now, Forecast, pressure panel, screen schedule | 60 s (15 s after a failure) | none |
| [`/api/strip/map`](#get-apistripmap) | GET | Pressure map: layers, radar, now | 10 min | none |
| [`/api/strip/anim`](#get-apistripanim) | GET | Pressure map: 48-hour forecast | 30 min | none |
| [`/api/car`](#get-apicar) | GET | Car | about 2 min, and after a button | none |
| [`/api/car/max-charge`](#post-apicarmax-charge) | POST | Car buttons | on a tap | trusted LAN |
| [`/api/heating`](#get-apiheating) | GET | Heating | about 2 min, and after a button | none |
| [`/api/heating/boost`](#post-apiheatingboost) | POST | Heating buttons | on a tap | trusted LAN |
| [`/api/lights`](#get-apilights) | GET | Lights | about 2 min, and after a tap | none |
| [`/api/lights/set`](#post-apilightsset) | POST | Light buttons | on a tap | trusted LAN |

"Trusted LAN" means LumaBoard's own check for clients allowed to change
things (its trusted networks); others get `403`.

```mermaid
flowchart LR
    S[LumaStrip] -->|GET /api/strip| B[LumaBoard]
    S -->|GET /api/strip/map, /anim| B
    S -->|GET/POST car, heating, lights| B
    B -->|/api/now, /api/forecast| WS[Weather Station]
    B -->|grid| OM[Open-Meteo]
    B -->|tiles| RV[RainViewer]
    B -->|states, services| HA[Home Assistant]
    B -->|status, max charge| CH[Car charger]
```

## GET /api/strip

The weather pages and the screen schedule, about 3 KB.

| | |
|---|---|
| Server code | `strip.py` (`build_strip`, `fetch_strip`, `pressure_view`) and `strip_data()` in `server.py` |

### Where the data comes from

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

### Example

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

### Fields

"Temp" means the board's temperature unit (`units.temp`), "wind" its wind
unit (`units.wind`). A number marked *nullable* is `null` when the station
didn't supply it; the strip shows `--`.

#### Top level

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
| `pressure` | object or `null` | Pressure at home for the Pressure page (below); `null` without station history |
| `note` | string | The Weather Station's most important message, or `""`. Warnings come before watches, then information. Wind speeds in it are already in the board's unit |

#### `now`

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

#### `pressure`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `now` | number | hPa | Sea-level pressure now |
| `change3h` | number | hPa | Change over the last 3 hours |
| `past` | array of numbers (≤ 24) | hPa | Hourly, oldest first, ending now (from the station) |
| `next` | array of numbers (≤ 48) | hPa | Hourly from the next hour (forecast) |

#### `hours[]`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `h` | string `HH` | local time | Start of the hour. The first entry is the hour we are in |
| `t` | number, nullable | temp | Forecast temperature, corrected with the station's own history |
| `r` | number | mm | Forecast rain in the hour |
| `p` | int | % | Chance of rain |
| `i` | string | | Picture |
| `day` | int | | `1` in daylight, `0` between sunset and sunrise |

#### `days[]`

| Field | Type | Unit | Meaning |
|---|---|---|---|
| `d` | string | | `Today`, then `Mon`, `Tue` ... |
| `hi`, `lo` | number, nullable | temp | Forecast high and low |
| `r` | number | mm | Forecast rain for the day |
| `p` | int | % | Chance of rain |
| `g` | number, nullable | wind | Strongest forecast gust (model gust, not scaled to the station) |
| `i` | string | | Picture |

#### Picture names

`clear`, `partly`, `cloud`, `drizzle`, `rain`, `snow`, `storm`. The strip
draws an unknown name as nothing, so new names can be added on the server
before the firmware knows them.

### Errors and edge cases

| Situation | What LumaBoard sends | What the strip does |
|---|---|---|
| Weather Station down or not set | `200` with `now: null`, `hours: []`, `days: []`, `note: ""` | Now page: "Station quiet"; empty chart |
| Station alive but forecast failing | `now` filled, `hours`/`days` empty | Now page as normal |
| LumaBoard unreachable or not `200` | — | Before any data: full-screen message with the address and HTTP code. After: keeps the last data, retries every 15 s |
| Reply isn't valid JSON | — | Treated as a failed fetch |

### Compatibility rules

- New fields can be added at any time; the firmware ignores what it doesn't
  read (ArduinoJson only looks up the keys it needs).
- Strings are kept short for fixed-size buffers on the ESP32: `now.text` 23
  characters, `note` 139, picture names 9, day names 5. Longer text is cut.
- Removing or renaming a field, or changing its unit, needs `v` bumped and a
  firmware update.

## GET /api/strip/map

The map's fixed layers and "now", in pixels of the 392 × 172 map box (x right,
y down), about 20 KB. Server code: `isobars.py` (`map_frame`) and `radar.py`.

```json
{
  "w": 392, "h": 172, "f": 0, "frames": ["Now", "+12 h", "+24 h", "+48 h"],
  "label": "Now, Tue 18:00", "error": "",
  "home": [193, 94],
  "land": [[0, 12, 80, 140, 391], [1, 11, 81, 139, 391]],
  "coast": [[12, 0, 14, 3, 15, 7]],
  "rain": [[40, 10, 14, 2, 20, 22, 3]],
  "radarTime": 1797960600, "radarLabel": "Radar 17:30",
  "isobars": [{"p": 1012, "pts": [0, 44, 120, 41, 391, 52]}],
  "centres": [["L", 46, 57, 968]],
  "fronts": [{"t": "cold", "s": 1, "pts": [200, 0, 190, 80, 170, 171]}]
}
```

| Field | Meaning |
|---|---|
| `land` | Rows `[y, x0, x1, x0, x1, ...]`: land runs to fill |
| `coast` | Lines as flat `[x, y, x, y, ...]` |
| `rain` | Rows `[y, x0, x1, strength, ...]`, strength 1 (drizzle) to 5 (very heavy); missing if the radar failed (`radarError` says why) |
| `radarLabel` | When the radar frame was taken, local time |
| `home` | Home marker `[x, y]` (from LumaBoard's weather latitude/longitude) |
| `isobars[]` | `p` hPa, `pts` flat line; every 1 hPa |
| `centres[]` | `[kind, x, y, hPa]`, kind `H` or `L`, at most 3 |
| `fronts[]` | `t` `cold`/`warm`/`stat`, `s` side for the symbols (+1: the left normal of the line in screen space, −1: the right), `pts` flat line. Estimated; see [the map](map.md#estimated-fronts) |
| `f`, `frames`, `?f=N` | Older frame stepping (0 now, 1 +12 h, 2 +24 h, 3 +48 h); the strip uses `/api/strip/anim` instead |
| `error` | Why the pressure forecast is missing, or `""` |

## GET /api/strip/anim

The forecast the map plays: every half hour from this hour to +48 h (97
frames), about 200 KB. Same pixel space and the same `isobars`, `centres` and
`fronts` as above. Fields are blended between the forecast's hours, so things
move in small steps. Frames are cached one by one and worked out ahead in the
background; the reply is normally instant.

| Field | Meaning |
|---|---|
| `step` | Minutes between frames (30) |
| `frames[].m`, `frames[].h` | Minutes and whole hours ahead of this hour |
| `frames[].label` | `Now`, then day and time, e.g. `Tue 21:30` (local time) |

```json
{
  "step": 30, "error": "",
  "frames": [
    {"h": 0, "m": 0, "label": "Now", "isobars": [...], "centres": [...], "fronts": [...]},
    {"h": 3, "m": 210, "label": "Tue 21:30", "isobars": [...], "centres": [], "fronts": [...]}
  ]
}
```

## GET /api/car

```json
{"configured": true, "status": "charging", "words": "Charging", "mode": "smart_charge",
 "maxCharge": false, "online": true, "car": "Skoda Enyaq (2021-)",
 "canStart": true, "canSwitch": true, "charging": true, "powerKw": 7.2}
```

| Field | Meaning |
|---|---|
| `configured` | `false` (and nothing else) when car charging isn't set up |
| `error` | Shown instead of the state when the charger can't be read |
| `status` | `unplugged`, `plugged_in`, `charging`, `paused`, ... |
| `words` | What to show, e.g. "Plugged in, waiting for the cheap rate" |
| `mode` | `smart_charge` or `max_charge` |
| `maxCharge` | Charging at full speed now |
| `car` | The charger's car profile name; picks the [car profile](car-profiles.md) |
| `canStart`, `canSwitch` | Whether **Charge now** / **Back to smart** can be pressed |
| `charging`, `powerKw` | Charging now, and at what power |

## POST /api/car/max-charge

Body `{"enabled": true}` (Charge now) or `{"enabled": false}` (Back to smart).
Reply `{"ok": true, "message": "..."}`; the strip shows `message`.

## GET /api/heating

```json
{"configured": true, "mode": "heat", "heating": true, "current": 18.8, "target": 19.0,
 "eco": false, "boost": true, "boostEnds": "2026-12-22T17:49:31+00:00",
 "canBoost": true, "canCancel": true, "canChoose": true, "previous": 19.0,
 "minTemp": 12.0, "maxTemp": 25.0, "durations": [30, 60, 120, 180]}
```

| Field | Meaning |
|---|---|
| `configured`, `error` | As for the car |
| `mode` | Thermostat mode, `heat` or `off` |
| `heating` | The boiler is firing |
| `current`, `target` | Room temperature and set point, °C |
| `eco` | Eco preset on (boost is greyed out) |
| `boost`, `boostEnds` | Boosting, and when it ends (ISO UTC; the strip shows local HH:MM) |
| `previous` | Set point to go back to after the boost |
| `canBoost`, `canCancel` | Buttons available |
| `canChoose` | A chosen temperature and length are possible (Home Assistant has the helpers); otherwise **Boost** runs HA's boost script |
| `minTemp`, `maxTemp`, `durations` | Limits for the controls |

## POST /api/heating/boost

| Body | Does |
|---|---|
| `{"on": true, "temp": 21.0, "minutes": 60}` | Boost to a chosen temperature for a chosen time (0.5° steps) |
| `{"on": true}` | Run Home Assistant's own boost script |
| `{"on": false}` | Cancel the boost |

Reply `{"ok": bool, "message": "..."}`.

## GET /api/lights

```json
{"configured": true, "lights": [{"id": "light.mirror", "name": "Mirror", "on": false, "ok": true}]}
```

| Field | Meaning |
|---|---|
| `configured` | `false` unless `lights.enabled` is on and at least one entity is listed |
| `lights[]` | Up to 6. `id` Home Assistant entity, `name` the label (or HA's friendly name), `on`, `ok` (`false` if HA couldn't read it) |

## POST /api/lights/set

Body `{"entity": "light.mirror", "on": true}`. Only entities in LumaBoard's
`lights.entities` list can be switched (anything else gets `400`). Reply
`{"ok": bool, "message": "On" | "Off" | reason}`.

## Trying it

```powershell
curl.exe -s http://lumaboard.local:8101/api/strip
```

```powershell
curl.exe -s http://lumaboard.local:8101/api/strip/anim
```
