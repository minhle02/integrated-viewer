# User colors: intent

A **user color** is a color that the user gives to a thing of their own: a logcat filter, or a group of quick commands in the terminal. The user colors are one fixed set of 40 colors. They are not part of a theme.

The mockup is [filter-colors](../../ui-mockup/filter-colors/index.html).

## 1. Why

This section gives the reason for the feature.

- Today a filter and a group can have one of 10 colors. Real use needs many more: a user can have 50 filters.
- Today the 10 colors are the mark colors of the theme. They are quiet by design, so that a theme does not look loud. A filter is there to make lines stand out, so its color must be clear. "Red" must look red.
- The marks also color errors, warnings, status dots, the terminal text and the plugins. A change to the filter colors must not change those.

## 2. Terms

This section gives the words that this feature uses.

| Term | Meaning |
|---|---|
| hue | One of 8 color families: Red, Orange, Yellow, Green, Cyan, Blue, Purple, Magenta. |
| true color | The pure color of a hue, such as `#ff0000` for Red. |
| shade | One of 5 forms of a hue: lightest, lighter, true, darker, darkest. |
| user color | One hue in one shade, such as Blue lighter. There are 8 × 5 = 40. |
| style | How a filter shows its color: **Color** or **Highlight**. |
| Color (style) | The text of the line takes the user color. |
| Highlight (style) | The user color goes behind the line. The text is black or white. |
| picker | The control that shows the true colors and the **More colors** menu. |

## 3. What the user gets

This section describes the colors, the picker and the rows.

### 3.1 The colors

- There are 8 hues, each in 5 shades:

  | Shade | How it is made |
  |---|---|
  | lightest | The true color with 60 % white |
  | lighter | The true color with 30 % white |
  | true | The true color, unchanged |
  | darker | The true color with 30 % black |
  | darkest | The true color with 55 % black |

- The true colors are: Red `#ff0000`, Orange `#ff8000`, Yellow `#ffff00`, Green `#00ff00`, Cyan `#00ffff`, Blue `#0000ff`, Purple `#8000ff`, Magenta `#ff00ff`.
- The 40 colors are the same in every theme, dark or light. A theme does not change them.
- The name of a user color is its hue and its shade, such as **Blue lighter**. The name of a true color is the hue only, such as **Blue**.

### 3.2 The picker

- The picker shows the 8 true colors in one row. Then it shows the button **More colors ▾**.
- **More colors** opens a menu with all 40 colors in a grid. The grid has 8 columns, one for each hue, and 5 rows, from lightest at the top to darkest at the bottom. The true colors are the middle row. A small gap separates the middle row from the rows above and below it.
- The menu shows the name of the color under the mouse. It also shows **Middle row: the true colors**.
- A click on a color picks it and closes the menu. A click outside the menu closes it with no change.
- A ring marks the picked color, in the row of true colors or in the menu.
- If the picked color is not a true color, no true color has a ring. The button **More colors** then shows a small square of the picked color.

### 3.3 The filter dialog

- The **Color** row of the dialog has the picker. For a positive filter, the button **None** stays after the picker, as now.
- Under the **Color** row, a new row **Style** has:
  - A segmented control with two buttons: **Color** and **Highlight**.
  - A small box with the word **Text**, on the background of the log. The box shows the word as the line will look: in the picked color, or highlighted.
- A new filter has the style **Color**.
- A new color filter has the color **Cyan**.
- With **None**, the box shows **Text** as a plain line.
- For a negative filter, the **Color** row says **none: its lines are hidden**, as now. The **Style** row stays, so that the dialog does not move, but it is empty.
- The filter list in the side panel shows the name of each filter in its color and style.

### 3.4 The log

- **Color**: the text of the whole line takes the user color, in all columns, as a filter color does now.
- **Highlight**: the user color fills the background of the whole line. The text of all columns is black or white: the one with more contrast on that color.
- A selected line in **Color** has the usual selection background, and the text keeps the user color.
- A selected line in **Highlight** keeps its background. A frame in the focus color, 2 pixels wide, shows that the line is selected.
- Search hits keep their own highlight on top of the line, in both styles.
- When several filters match a line, the line takes the color and the style of the same filter as now.
- Lines that no filter colors keep their level colors: warnings yellow, errors red, from the theme, as now.

### 3.5 Quick Commands

- Each group in **Manage quick commands** has the picker, in place of the 10 squares. Groups have no style.
- The tab of a group shows its color, as now.
- A new group gets the true color that the fewest groups have. If two or more have the fewest, it gets the first of them, in the order of the hues.

### 3.6 Where it applies

- The logcat app, the integrated app (its small logcat view, its logcat page and its terminal) and the terminal app, on desktop and web.
- VSCode: the filter form has the same picker, **Style** row and **Text** box. The log shows the same 40 colors, not colors of the VSCode theme.
- A TypeScript UI of an integrator gets the 40 colors from the app with the state. It needs no copy of its own.
- The gallery (`iv_ui_gallery`) shows the picker and the **Text** box.

### 3.7 Saved filters and groups

- The saved filter list and the saved groups keep the user color and, for filters, the style.
- Filters and groups saved with the 10 old colors get a user color as follows. Their style is **Color**.

  | Old color | User color |
  |---|---|
  | red | Red |
  | orange | Orange |
  | yellow | Yellow |
  | olive | Yellow darker |
  | green | Green |
  | teal | Cyan darker |
  | blue | Blue |
  | violet | Purple |
  | pink | Magenta lighter |
  | brown | Orange darkest |

## 4. Rules

This section lists the rules that the feature obeys.

- The user chooses. The app never changes a user color to make it easier to read on a theme, and it does not warn. Some colors are hard to read as text on some themes, such as Blue on a dark theme. The user can pick a lighter shade, or **Highlight**.
- In **Highlight**, the text is always readable: black or white on any of the 40 colors has a contrast of at least 4.5.
- The user colors do not change the mark colors. Errors, warnings, status dots, the terminal text and the plugins keep the marks of the theme.
- The features know a user color only as a hue and a shade. They do not know the RGB values. A change to the 40 colors needs no change in logcat or in the terminal.
- A saved color that the app does not know reads as if no color were saved: no color for a positive filter, Cyan for a color filter, and Blue for a group. A saved style that the app does not know reads as **Color**.
