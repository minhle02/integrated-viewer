# Top bar of two rows: design

**Status: built 2026-12-09 on desktop and web; awaiting your check by hand.**

The top bar is one row today: it is compact, but short of room, and the quick filter and the search share one place through two tabs. It becomes two rows, in four groups side by side.

## 1. Layout

```
┌─────────────┬──────────────────────────┬─────────────────────────────────────────────────────────────┬──────────────────┐
│ Open files  │ ▯ R5CT4021ABC         ▾  │ [PID ][Aa] [TID ][Aa] [Tag   ][Aa] [Message     ][Aa] V D I W E F S │ [ ▭ | ☾ | ☀ ]    │
│             │ [▷ Start ] [⏸]           │ [ Search the whole line, Enter searches            ][Aa][Re]        │ [Theme: Default▾]│
└─────────────┴──────────────────────────┴─────────────────────────────────────────────────────────────┴──────────────────┘
```

| Group | Row 1 | Row 2 |
|---|---|---|
| 1 | Open files | |
| 2 | the device drop-down | Start (Stop, Retry), and Pause |
| 3 | the four quick-filter boxes with their case buttons, then the 7 level buttons | the search box, its case button and **Re** |
| 4 | System, Dark or Light (the buttons of today) | **Theme:** a drop-down, with **Default** only for now |

- Thin vertical lines divide the groups.
- The Quick filter and Search tabs are gone: both are always there.
- **Ctrl+F** (⌘F) goes to the search box of row 2, where it is, and selects its text. No tab changes.
- Group 2 is left out where the app has no devices (a page without them); the bar keeps its two rows.
- The groups are as wide as they need to be, except group 3, which takes what is left. Its two rows end together: row 1 at the last level button, row 2 at the **Re** button. When the window is narrow, the four quick-filter boxes give way, tag first and then PID and TID, and the search box with them. Everything else keeps its width.
- The bar is about 72 px high, where it was 40: two controls of 24, a gap of 4, and 8 above and below. The log and the panels lose that much.

## 2. Theme

The three-way choice of today stays: System follows the computer, and is what the app starts with. The drop-down is for the look itself and holds only **Default**, the Graphite look; choosing is remembered by the bar and changes nothing yet. Later a look is a name with a palette for dark and for light, and the choice of mode and the choice of look stay apart.

## 3. Changes

| Where | What |
|---|---|
| `ui::Toolbar` | `begin` takes a number of rows and is as high as they need; `divider` is as high as the rows. |
| `StreamControls` | Two rows instead of one: the chooser, then Start or Stop and Pause under it. |
| `TopBar` | The four groups; the tabs and `TopTab` go; the search field is always drawn; the theme drop-down. |
| Tests | The UI tests click at fixed places: the top bar's controls move, and all else is lower by the new height. |
| Docs | INTENT 5.3 no longer says tabs; the desktop checklist. |

## 4. How narrow it can be

The groups keep their width and the four quick-filter boxes give way, down to 52 (PID, TID), 96 (tag) and 100 (message). With devices that is about 1170 px of window; without devices about 980. These sizes are worked out from the widths, not measured in a window. Narrower than that the bar is not designed for.

## 5. Not in this change

- Other looks than Default.
- Remembering the choices between runs.
