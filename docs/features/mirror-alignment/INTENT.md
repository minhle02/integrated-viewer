# Mirror alignment: intent

This file says what the user gets when each mirror of the Integrated page can put its picture at the left, in the middle, or at the right.

Now the picture of a mirror is always in the middle of its area. When the picture is narrower than the area, such as a portrait display in a wide area, there is an equal bar at each side. The user cannot move the picture to one side.

After this feature, the View panel of the Integrated page has the section **Picture alignment**. It has a row for each mirror of the layout. In each row, the user chooses **Left**, **Center** or **Right**. The app keeps the choice of each mirror between runs. The [menu bar](../menu-bar/INTENT.md) feature comes before this one: it gives the View panel, the layouts and the second mirror.

The [menu bar mockup](../../ui-mockup/menu-bar/index.html) shows each case, in cases 9, 10 and 11.

These words have one meaning in the documents of this feature. The words View panel, layout, mirror and integrator have the meanings that the [menu bar intent](../menu-bar/INTENT.md) gives. The words widget and page have the meanings that the [integrated view intent](../integrated-view/INTENT.md) gives.

| Term | Meaning |
|---|---|
| area | The part of a mirror under its toolbar, where the picture goes. |
| picture | The video of the display, as large as the area lets it be, with the shape of the display. |
| bar | A part of the area that the picture does not fill. |
| alignment | Where the picture goes across the area: **Left**, **Center** or **Right**. |
| first mirror | The mirror at the top of the Integrated page, in each layout. |
| second mirror | The mirror under the first mirror, in each layout that has two mirrors: **Two mirrors, terminal**, **Two mirrors** and **Two mirrors, logcat**. |

## 1. What the user gets

This section lists what the user can do.

### 1.1 The section in the View panel

- The View panel of the Integrated page has the section **Picture alignment**, under the pictures of the layouts. A divider is between them.
- The section has one row for each mirror of the layout now:

  | Layout | Rows |
  |---|---|
  | **Mirror, terminal, logcat** | **Mirror 1** |
  | **Two mirrors, terminal**, **Two mirrors**, **Two mirrors, logcat** | **Mirror 1**, then **Mirror 2** |

- The rows name the mirrors as the pictures of the layouts with two mirrors do: the first mirror is **Mirror 1**, and the second mirror is **Mirror 2**.

- Each row has the name of the mirror, then three buttons side by side: **Left**, **Center** and **Right**. Each button has an icon and its word. The button of the alignment now is marked.
- A click on a button changes the alignment of that mirror at once. The panel stays open, so the user sees the picture move and can set the other row.
- Esc, or a click outside the panel, closes it, as now. A click on a layout closes it, as now.

### 1.2 The picture

- **Left** puts the picture at the left edge of the area. All the bar is at the right.
- **Center** puts the picture in the middle. The bar is the same at each side, as now. **Center** is the alignment at the first start.
- **Right** puts the picture at the right edge of the area. All the bar is at the left.
- Up and down, the picture stays in the middle, with each alignment.
- When the picture fills the width of the area, the alignment changes nothing. This is so for a display that is wide for its area, such as the cluster display of a car.
- The alignment applies while the mirror shows a picture. It does not move the text of a mirror that has no picture.
- All that the picture does now goes with it: the touches, the mouse wheel, the frame of the keyboard focus, the shapes of the plugins, and the picture of a stopped mirror.

### 1.3 Each mirror keeps its own alignment

- Each mirror has its own alignment. A change to one does not change the other.
- The app keeps the alignment of each mirror between runs, with the layout.
- The second mirror keeps its alignment while the layout does not show it. When the user picks a layout with two mirrors again, the second mirror has the alignment that it had.
- The alignment stays when the mirror changes its display or its device, when it stops and starts, and when the user goes to the Logcat page and back.

## 2. Where it works

This section lists each target.

| Target | Picture alignment |
|---|---|
| Integrated app, desktop | Yes. |
| Integrated app, web | Yes, as on the desktop. |
| Standalone scrcpy app, desktop and web | No. The picture stays in the middle. |
| Standalone logcat app and standalone terminal app | No. They have no mirror. |

The VSCode extension does not change. It has its own TypeScript UI.

## 3. Targets

This section lists the numbers that the feature must meet. Use a release build to measure them.

| What | Target |
|---|---|
| A click on an alignment | The next frame shows the picture in its new place. |
| A frame of a mirror | Not slower than before this feature. |
| Memory of the app | No more than before this feature, to within 1 KB. |

## 4. Not in this feature

This section lists what this feature does not do. Each item can come later.

- An alignment up and down: top, middle and bottom.
- The alignment in the standalone scrcpy app.
- A picture larger than its area, or a zoom.
- An alignment for each display or each device, in place of each mirror.
