# Themes: intent

A **theme** is a named set of colors and corner sizes. Each theme has a dark form and a light form, such as **Graphite Dark** and **Graphite Light**. The user picks a theme and its form from one drop-down. The pick changes the whole window at once.

The mockups are [theme-picker](../../ui-mockup/theme-picker/index.html), for the drop-down, and [themes](../../ui-mockup/themes/index.html), for the colors of each theme.

## 1. What the user gets

This section describes the drop-down and what a pick does.

- **The integrated app.** The drop-down is at the right end of the device bar. It replaces the three buttons for system, dark and light. The desktop app and the web page have it.
- **The logcat app.** The logcat app has the same device bar, with the drop-down at its right end. It replaces the three buttons and the drop-down **Theme: Default**. The desktop app and the web page have it. See [Logcat in one view](../logcat-one-view/INTENT.md).
- **The list.** The first row is **System**, in italic. Under it, the drop-down lists ten rows, by theme, dark before light. A line separates System and each theme:
  1. Graphite Dark, Graphite Light
  2. Deep Dark, Deep Light
  3. Studio Dark, Studio Light
  4. Stone Dark, Stone Light
  5. Slate Dark, Slate Light
- **The button** shows a palette icon and the name of the theme in use, such as **Stone Light**.
- **A pick applies at once** to all of the window: the three widgets, the Logcat page, the rail, the popups, the dialogs and the colors of the terminal.
- **The first start follows the system.** With no saved pick, the app uses Graphite Dark when the system is dark, and Graphite Light when the system is light. The row **System** is marked, and the theme row in use has the chip **system**. When the system changes between dark and light, the app changes with it.
- **A pick stays.** After a pick, the app keeps the theme between runs and no longer follows the system. The chip **system** goes away.
- **System follows the system again.** A click on **System** removes the saved pick. The app uses Graphite Dark or Graphite Light, as the system is, and changes with the system again. The next start also follows the system.
  - The integrated app and the logcat app share the pick. A pick in one app applies in the other at its next start.
  - The desktop apps keep the pick on the computer. The web pages keep it in the browser.
- **The other apps.** The scrcpy app and the terminal app have no drop-down. They use Graphite and follow the system, as now.
- **The gallery** (`iv_ui_gallery`) has the same drop-down, to show each theme.
- **VSCode** does not change. Its pages use the colors of the VSCode theme.

## 2. The themes

This section lists the themes and the idea of each one. The colors are in the [themes](../../ui-mockup/themes/index.html) mockup.

| Theme | Idea | Corners (controls, popups) |
|---|---|---|
| Graphite | Neutral greys. The toolbars are lighter than the log. Color only where it has a meaning. The colors stay as now. The corners are larger. | 4, 6 |
| Deep | The toolbars and panels are darker than the content, as in the default theme of VSCode. Quiet edges. A blue main button. | 4, 6 |
| Studio | Flat mid-grey surfaces. Controls show by their fill more than by their edges. | 5, 7 |
| Stone | Warm greys, as paper and charcoal. An amber focus. | 3, 5 |
| Slate | A small cool tint. The panels are lighter than the editor area, as in JetBrains IDEs. | 4, 6 |

## 3. Rules

This section lists the rules that all themes obey.

- Each theme, dark and light, passes the readability checks of today: text, secondary text and each mark color have a contrast of at least 4.5 against what is behind them.
- A theme changes the colors and the corner sizes only. It does not change the fonts, the sizes of controls, the spacing or the layout.
- A view never names a color. It names a purpose, and the theme gives the color.
- If the saved pick names a theme that the app does not know, the app acts as if there is no saved pick.
- If the app cannot keep the pick, the pick still applies until the app closes. The log tells why.
- A picture run (`--screenshot`) reads no settings and saves nothing. It follows the system, or it takes a theme name such as `stone-light` after the file name. The words `dark` and `light` stay, for Graphite. The logcat app, the integrated app and the gallery take these words.
