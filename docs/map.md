# The map, radar and fronts

Everything on the map is worked out in LumaBoard and sent as pixels for the
strip's 392 × 172 map box. The strip only fills runs and draws lines.

```mermaid
flowchart LR
    NE["Natural Earth 10 m land<br/>(cut once by tools/make_coast.py)"] --> LAND["Land runs + coastline<br/>projected to pixels"]
    OM["Open-Meteo grid<br/>1° spacing, every 3 h"] --> P["Sea-level pressure"]
    OM --> T["850 hPa temperature,<br/>humidity, wind"]
    P --> ISO["Isobars every 1 hPa<br/>(upsample x6, marching squares,<br/>Douglas-Peucker)"]
    P --> HL["Highs and lows"]
    T --> TE["theta-e"] --> TFP["Thermal front parameter"] --> FR["Fronts: cold / warm / stationary"]
    RV["RainViewer zoom-7 tiles"] --> PNG["PNG decode (stdlib)"] --> RAIN["Rain runs, 5 strengths"]
    LAND --> MAP["/api/strip/map"]
    ISO --> MAP
    HL --> MAP
    FR --> MAP
    RAIN --> MAP
    ISO --> ANIM["/api/strip/anim<br/>97 half-hour frames"]
    HL --> ANIM
    FR --> ANIM
```

## Projection

The map is a plain latitude/longitude box centred on home, 2° of latitude
tall, with the longitude span set so that shapes are true at the middle
latitude (392 / 172 × the latitude span ÷ cos(latitude)). The land, coast,
isobars and fronts all use the same `project()`; radar tiles (Web Mercator) are
sampled through the inverse, `unproject()`.

## Land and coast

`tools/make_coast.py` (in LumaBoard) reads Natural Earth's 10 m land polygons,
clips them to a box a little bigger than the map, removes the edges that are
only seams between Natural Earth's pieces (so they don't draw as coast), and
simplifies to about a third of a pixel. LumaBoard fills the land with a
scanline even-odd fill and sends `land` as rows of `[y, x0, x1, ...]`.

## Isobars and highs/lows

Hourly sea-level pressure for a 1° grid with a 4° margin all round (one
Open-Meteo request, refreshed every 3 hours). For each frame the grid is
bilinearly upsampled six times, contoured every 1 hPa with marching squares,
joined into lines, projected and simplified. A high or low is a point that is
the extreme of its neighbourhood by at least 3 hPa.

## Estimated fronts

Weather fronts are drawn by forecasters; there is no free source of them as
data. LumaBoard estimates them with the standard automatic method, the
**thermal front parameter** (TFP) on 850 hPa equivalent potential temperature
(θe):

1. θe from the 850 hPa temperature and humidity at each grid point, smoothed
   once.
2. Its gradient ∇θe, strength |∇θe| and direction n̂ (pointing to the warm
   side).
3. TFP = −∇|∇θe| · n̂. A front lies where TFP = 0 **and** TFP increases
   towards the warm side (the middle of the frontal zone), **and** |∇θe| is at
   least 2.5 K per 100 km.
4. The 850 hPa wind across the front decides the kind: blowing from the cold
   side faster than 1.5 m/s is a **cold** front, from the warm side a **warm**
   front, otherwise **stationary**. Occlusions are not identified.
5. Lines shorter than 24 px are dropped. Each front comes with the side the
   symbols go (the way it is moving).
6. For the animation the temperature and humidity are averaged over 3 hours
   either side first, and a front that shows in only one frame (with nothing
   within 40 px in the frame before or after) is dropped, so fronts glide
   rather than blink.

The map is only about 220 km from top to bottom, so a typical front crosses it
in about half a day. That is why the animation runs every half hour, with the
fields blended between the forecast's hours: at 3-hour steps a front jumped
more than 100 px a frame.

!!! note "How good is it?"
    On a 1° grid the fronts land in the right places, in the kinks of the
    isobars, most of the time, but they can flicker between frames and won't
    always match the Met Office chart. The strip labels nothing as official.

## Rain radar

RainViewer's free tiles are Web Mercator PNGs up to zoom 7 in one colour
scheme. LumaBoard fetches the latest past frame's tiles over the map, decodes
them with a small standard-library PNG reader (the server has no imaging
library), sorts each pixel into five strengths by colour, and sends `rain` as
rows of `[y, x0, x1, strength, ...]`. It is cached for 5 minutes and only drawn
on the Now frame.

## The player on the strip

`ui_map.cpp` keeps the land/coast/radar layers (`MapData`) and up to 97 forecast
overlays (`MapAnim`) in PSRAM. An LVGL timer steps through them only while the
Pressure page is on screen, repainting the canvas each time. It starts from
Now whenever you swipe to the page, the label at the top shows the day and time
of each frame (and how far ahead), and a bar along the bottom fills up to +48 h,
with a tick at +24 h. The pages don't move on by themselves until the forecast
has played once.

```mermaid
stateDiagram-v2
    [*] --> Now
    Now --> Forecast: after 4 s
    Forecast --> Forecast: next half hour every 0.4 s
    Forecast --> Last: +48 h
    Last --> Now: after 2.5 s
    Now --> Paused: tap
    Forecast --> Paused: tap
    Paused --> Forecast: tap
```
