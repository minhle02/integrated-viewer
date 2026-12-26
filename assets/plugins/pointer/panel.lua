-- Where the mouse is on the device's display, in display pixels, and checks of
-- the overlay's selections. The overlay is on the first mirror, so the tools
-- are on the card of the first mirror only.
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

-- The global is the channel of the first mirror.
local firstMirror = scrcpyChannel

local lastPress = nil
local picked = "Picked: -"

local function at(x, y)
  return string.format("%.0f, %.0f", x, y)
end

mirrorOverlay.onInput(function(event)
  if event.kind == "press" then
    lastPress = at(event.x, event.y)
  end
end)

-- Each one loops until a selection ends with a reason, such as "cancelled"
-- after Esc. A second press of the button ends the task at its wait.
local function region()
  while true do
    local box, why = mirrorOverlay.selectRegion()
    if not box then
      picked = "Region: " .. why
      return
    end
    mirrorOverlay.rect(box.x, box.y, box.w, box.h, { stroke = "yellow", width = 2 })
    mirrorOverlay.text(box.x, box.y + box.h + 4,
      string.format("%.0f x %.0f", box.w, box.h), { fill = "yellow" })
    picked = string.format("Region: %s, %.0f x %.0f", at(box.x, box.y), box.w,
      box.h)
  end
end

local function point()
  while true do
    local x, y = mirrorOverlay.selectPoint()
    if not x then
      picked = "Point: " .. y  -- the reason
      return
    end
    mirrorOverlay.circle(x, y, 10, { stroke = "accent", width = 2 })
    mirrorOverlay.text(x + 14, y - 8, at(x, y), { fill = "accent" })
    picked = "Point: " .. at(x, y)
  end
end

local function clear()
  mirrorOverlay.clear()
  picked = "Picked: -"
  lastPress = nil
end

-- A rotation clears the overlay.
mirrorOverlay.onResize(function()
  picked = "Picked: -"
end)

plugin.registerMirrorPluginCard{ build = function(card, channel)
  if channel ~= firstMirror then
    card:add(ui.Custom{ width = 268, height = 20, draw = function(ui)
      ui.text(0, 2, "The overlay is on the first mirror.", { fill = "dim" })
    end })
    return
  end
  local tools = ui.GridLayout{ rows = 1, cols = 3, title = "POINTER" }
  tools:at(1, 1, ui.IconButton{ icon = "square-dashed", text = "Region",
    onPressed = region })
  tools:at(1, 2, ui.IconButton{ icon = "crosshair", text = "Point",
    onPressed = point })
  tools:at(1, 3, ui.IconButton{ icon = "eraser", text = "Clear",
    onPressed = clear })
  card:add(tools)

  card:add(ui.Custom{ width = 268, height = 74, draw = function(ui)
    local x, y = mirrorOverlay.pointer()
    local w, h = mirrorOverlay.size()
    ui.text(0, 0, "Mouse: " .. (x and at(x, y) or "-"), { fill = "text" })
    ui.text(0, 18, "Press: " .. (lastPress or "-"), { fill = "dim" })
    ui.text(0, 36, picked, { fill = "dim" })
    ui.text(0, 54, "Display: " .. (w and string.format("%.0f x %.0f", w, h) or "-"),
      { fill = "dim" })
  end })
end }
