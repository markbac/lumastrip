# Car profiles

The Car page draws the plugged-in car from its real side profile, in its own
paint colour. LumaBoard's `/api/car` reply gives the charger's car name (for
example "Audi Q8 e-tron Sportback (2024-2024)"); the first profile with a
matching word is used.

| Words matched | Profile | Colour |
|---|---|---|
| `Q8`, `e-tron` | Audi Q8 e-tron Sportback | silver |
| `Enyaq` | Škoda Enyaq | olive green |
| `Elroq` | Škoda Elroq | steel grey |
| anything else | the first one | |

The car is dimmed when unplugged and has a yellow bolt while charging. The
wheels are drawn on top as circles.

## How they are made

`tools/trace_car.py` makes `src/car_shapes.h` from side-on photos. The photos
are not in the repo; pass their paths:

```powershell
python tools/trace_car.py enyaq.png elroq.webp q8.webp
```

```mermaid
flowchart LR
    PH["Side photo"] --> ROUGH["Rough outline<br/>(a dozen hand-placed points<br/>on a 100 x 44 grid)"]
    ROUGH --> EDGE["Per column: the first strong<br/>colour edge coming down<br/>from the sky, within 3 units"]
    EDGE --> SM["Smooth: median of 9,<br/>mean of 5"]
    PH --> WIN["Side windows<br/>(hand-placed, corners rounded)"]
    SM --> RLE["Runs of body / glass<br/>on a 150 x 66 canvas"]
    WIN --> RLE
    RLE --> H["src/car_shapes.h"]
```

Each car's entry in `CARS` places the photo on the grid: the x of the front
bumper, pixels per grid unit (the car is 100 units long), the y of the wheel
centres (grid y 32), the wheel centres and radius, and the sill line. It also
writes `tools/car_preview.png` (not committed) to check the result.

## Adding a car

1. Find a clean side-on photo with the car facing left on a plain background.
2. Add an entry to `CARS` in `tools/trace_car.py` with a rough outline and the
   windows, and run the tool.
3. Add a line to `LOOKS` in `src/ui_home.cpp` with the words to match, the
   paint colour, and the wheel centres and radius in canvas pixels (grid × 1.5).
