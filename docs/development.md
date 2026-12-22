# Changing and adding pages

## Changing what a page shows

Most changes are on the LumaBoard side: change the reply in `strip.py`,
`isobars.py` or `home.py`, add a test in `tests/test_lumaboard.py`, deploy.
The strip picks it up on its next fetch. Reflash only when the layout or a new
field needs drawing.

## Adding a page

1. **LumaBoard**: add an endpoint (or a key in `/api/strip`) that returns what
   the page draws, already formatted, with a test. Keep it small.
2. **Data**: add a struct to `ui.h` and a `fetch_…()` in `main.cpp` that
   fills it and calls your `ui_…()` under `display_lock()`.
3. **Page**: add `ui_build_…(lv_obj_t *page)` (declared in `ui_common.h`) in a
   new `ui_….cpp`, and call it from `ui_init()` with `ui_new_page()`. The page
   joins the swipe loop in the order it is built (at most `MAX_PAGES`, 6 now:
   raise it in `ui.cpp`).
4. **Buttons**: add a `UiActionKind`, call `ui_queue()` from the button, and
   handle it in `run_action()` in `main.cpp` (POST, `ui_toast()`, re-fetch).
5. **Docs**: add the endpoint to [API](api.md), the page to
   [The pages](pages.md), and Doxygen comments to the new code.

## Helpers (`ui_common.h`)

| Helper | Use |
|---|---|
| `ui_label`, `ui_centered`, `ui_text` | text |
| `ui_canvas(parent, x, y, w, h, draw_cb)` | an area drawn in a draw callback |
| `ui_dot`, `ui_box`, `ui_line` | drawing inside a draw callback |
| `ui_button`, `ui_button_text`, `ui_button_enable` | buttons |
| `ui_queue`, `ui_toast` | button presses and their answers |

## Docs

This site is MkDocs Material (`mkdocs.yml`, pages in `docs/`) with Mermaid
diagrams; the code reference is Doxygen (`Doxyfile`). GitHub Actions builds
the firmware, both doc sets, and publishes them to GitHub Pages on every push
to `main`. To preview locally:

```powershell
pip install mkdocs-material
```

```powershell
mkdocs serve
```
