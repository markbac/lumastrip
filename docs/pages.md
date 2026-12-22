# The pages

Six pages in a loop. Swipe **left** for the next page and **right** for the
previous one; from Lights, a left swipe goes back to Now. On their own the
pages move on every 15 seconds, but not within a minute of a touch.

## Now

The weather picture (a moon after dark), temperature, feels-like, today's high
and low, rain so far (or lightning strikes), sunrise/sunset and UV, humidity,
pressure with its trend, the top gust today, and a compass with wind speed,
gust and where it is coming from. "Station quiet" means the weather station
hasn't been heard for 15 minutes.

## Forecast

The weather station's most important message, the next 12 hours as a
temperature line over rain bars, and four days with pictures, highs and lows,
rain and gusts.

## Pressure

The left of the page is a map around home: land (green), sea (blue),
coastline, isobars every 1 hPa with their values, H and L for highs and lows
inside the map, and a yellow dot for home.

1. **Now**, with the latest **rain radar** (grey drizzle, light blue light,
   blue moderate, purple heavy, yellow very heavy) and its time, for 4 seconds.
2. Then the **forecast plays** as an animation: every half hour to +48 h,
   0.4 s a frame (about 40 seconds), with the day and time at the top and a
   bar along the bottom showing how far ahead it is. The last frame stays for
   2.5 s, then it starts again from Now. Tap to pause. Swiping to the page
   always starts it from Now, and the pages wait for one full play before
   moving on.
3. **Estimated fronts** are drawn on the forecast: cold fronts blue with
   triangles, warm fronts red with half discs, stationary purple with both.
   The symbols point the way the front is moving. They are worked out from the
   forecast (see [The map, radar and fronts](map.md)), so treat them as a good
   guide, not the Met Office's analysis.

**Tap the map** to pause on a frame; tap again to carry on.

The right of the page shows the pressure at home now, the barometer word
(Stormy, Rain, Change, Fair, Very dry), the change over 3 hours and a line of
the last 24 hours (teal, from the station) and the next 48 (orange, forecast).

## Car

The car that's plugged in, drawn from its own side profile in its own colour
(see [Car profiles](car-profiles.md)), dimmed when unplugged, with a yellow
bolt while charging. Next to it: what the charger is doing, the charging power,
and the mode (smart charging at the cheap rate, or full speed).

| Button | Does |
|---|---|
| **Charge now** | Full speed until the car is full, at the normal rate. Only when a car is plugged in. |
| **Back to smart** | Back to charging in the cheap-rate slots. |

## Heating

Indoor temperature, what the thermostat is set to, whether the boiler is
heating, and the boost line ("Boost until 19:30, then back to 19.0°").

| Control | Does |
|---|---|
| **−** / **+** | Boost temperature in 0.5° steps (starts one degree above the thermostat) |
| **30m 1h 2h 3h** | Boost length |
| **Boost** | Boost to that temperature for that long. When Home Assistant has no helpers for a chosen boost, the controls are hidden and Boost runs its own boost script. |
| **Cancel** | Ends the boost now (shown while boosting) |

The answer appears for 4 seconds at the bottom of the screen, then the page
shows the new state.

## Lights

One big button per light (up to six) chosen in LumaBoard's settings. Yellow
means on. A tap switches it at once on screen and then in Home Assistant; if
that fails, the message says why and the button goes back.

## Screen on and off

The backlight follows LumaBoard's night schedule; a tap wakes it for a few
minutes. It is always on for the first minute after starting. Standing the
strip upside down flips the picture (and touch) after a second.

```mermaid
stateDiagram-v2
    [*] --> On: power on (1 minute)
    On --> Off: schedule says off, no touch for wakeMinutes
    Off --> On: tap
    Off --> On: schedule says on
    On --> On: touch (restarts the wake time)
```
