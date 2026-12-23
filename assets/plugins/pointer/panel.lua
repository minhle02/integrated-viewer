-- Where the mouse is on the device's display, in display pixels, and checks of
-- the overlay's selections. Plugin API 2.
--
-- Mouse: the position under the mouse now. Compare it with the device's
-- Pointer location (developer options).
-- Press: where the last press that went to the device was.
-- Region: drag rectangles, one after the other; each stays on the overlay, and
-- the card gives the corner and size of the last one.
-- Point: click points, one after the other; each stays on the overlay, and the
-- card gives the last one.
-- Region and Point stay lit while they select. Press the button again, or Esc,
-- to stop.
-- Clear: takes out the shapes of this plugin.

local lastPress = nil
local picked = "Picked: -"

local function at(x, y)
  return string.format("%.0f, %.0f", x, y)
end

overlay.onInput(function(event)
  if event.kind == "press" then
    lastPress = at(event.x, event.y)
  end
end)

-- Each one loops until a selection ends with a reason, such as "cancelled"
-- after Esc. A second press of the button ends the task at its wait.
local function region()
  while true do
    local box, why = overlay.selectRegion()
    if not box then
      picked = "Region: " .. why
      return
    end
    overlay.rect(box.x, box.y, box.w, box.h, { stroke = "yellow", width = 2 })
    overlay.text(box.x, box.y + box.h + 4,
      string.format("%.0f x %.0f", box.w, box.h), { fill = "yellow" })
    picked = string.format("Region: %s, %.0f x %.0f", at(box.x, box.y), box.w,
      box.h)
  end
end

local function point()
  while true do
    local x, y = overlay.selectPoint()
    if not x then
      picked = "Point: " .. y  -- the reason
      return
    end
    overlay.circle(x, y, 10, { stroke = "accent", width = 2 })
    overlay.text(x + 14, y - 8, at(x, y), { fill = "accent" })
    picked = "Point: " .. at(x, y)
  end
end

local function clear()
  overlay.clear()
  picked = "Picked: -"
  lastPress = nil
end

-- A rotation clears the overlay.
overlay.onResize(function()
  picked = "Picked: -"
end)

local tools = ui.GridLayout{ rows = 1, cols = 3, title = "POINTER" }
tools:at(0, 0, ui.IconButton{ icon = "square-dashed", text = "Region",
  onPressed = region })
tools:at(0, 1, ui.IconButton{ icon = "crosshair", text = "Point",
  onPressed = point })
tools:at(0, 2, ui.IconButton{ icon = "eraser", text = "Clear",
  onPressed = clear })
panel.add(tools)

panel.add(ui.Custom{ width = 268, height = 74, draw = function(ui)
  local x, y = overlay.pointer()
  local w, h = overlay.size()
  ui.text(0, 0, "Mouse: " .. (x and at(x, y) or "-"), { fill = "text" })
  ui.text(0, 18, "Press: " .. (lastPress or "-"), { fill = "dim" })
  ui.text(0, 36, picked, { fill = "dim" })
  ui.text(0, 54, "Display: " .. (w and string.format("%.0f x %.0f", w, h) or "-"),
    { fill = "dim" })
end })
