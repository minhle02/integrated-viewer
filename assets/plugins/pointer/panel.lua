-- Where the mouse is on the device's display, in display pixels, and checks of
-- the overlay's selections. Each mirror has its overlay, and the card of a
-- mirror works on the overlay of that mirror.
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

local function at(x, y)
  return string.format("%.0f, %.0f", x, y)
end

-- The tools of one mirror: its overlay, and what its card shows.
local function toolsOf(overlay)
  local tools = { overlay = overlay, lastPress = nil, picked = "Picked: -" }
  overlay.onInput(function(event)
    if event.kind == "press" then
      tools.lastPress = at(event.x, event.y)
    end
  end)
  -- A rotation clears the overlay.
  overlay.onResize(function()
    tools.picked = "Picked: -"
  end)
  return tools
end

local first = toolsOf(firstMirrorWindowsOverlay)
local second = toolsOf(secondMirrorWindowsOverlay)

-- Each one loops until a selection ends with a reason, such as "cancelled"
-- after Esc. A second press of the button ends the task at its wait.
local function region(tools)
  local overlay = tools.overlay
  while true do
    local box, why = overlay.selectRegion()
    if not box then
      tools.picked = "Region: " .. why
      return
    end
    overlay.rect(box.x, box.y, box.w, box.h, { stroke = "yellow", width = 2 })
    overlay.text(box.x, box.y + box.h + 4,
      string.format("%.0f x %.0f", box.w, box.h), { fill = "yellow" })
    tools.picked = string.format("Region: %s, %.0f x %.0f", at(box.x, box.y),
      box.w, box.h)
  end
end

local function point(tools)
  local overlay = tools.overlay
  while true do
    local x, y = overlay.selectPoint()
    if not x then
      tools.picked = "Point: " .. y  -- the reason
      return
    end
    overlay.circle(x, y, 10, { stroke = "accent", width = 2 })
    overlay.text(x + 14, y - 8, at(x, y), { fill = "accent" })
    tools.picked = "Point: " .. at(x, y)
  end
end

local function clear(tools)
  tools.overlay.clear()
  tools.picked = "Picked: -"
  tools.lastPress = nil
end

plugin.registerMirrorPluginCard{ build = function(card, channel)
  local tools = channel == firstMirror and first or second
  local overlay = tools.overlay
  local grid = ui.GridLayout{ rows = 1, cols = 3, title = "POINTER" }
  grid:at(1, 1, ui.IconButton{ icon = "square-dashed", text = "Region",
    onPressed = function() region(tools) end })
  grid:at(1, 2, ui.IconButton{ icon = "crosshair", text = "Point",
    onPressed = function() point(tools) end })
  grid:at(1, 3, ui.IconButton{ icon = "eraser", text = "Clear",
    onPressed = function() clear(tools) end })
  card:add(grid)

  card:add(ui.Custom{ width = 268, height = 74, draw = function(ui)
    local x, y = overlay.pointer()
    local w, h = overlay.size()
    ui.text(0, 0, "Mouse: " .. (x and at(x, y) or "-"), { fill = "text" })
    ui.text(0, 18, "Press: " .. (tools.lastPress or "-"), { fill = "dim" })
    ui.text(0, 36, tools.picked, { fill = "dim" })
    ui.text(0, 54, "Display: " .. (w and string.format("%.0f x %.0f", w, h) or "-"),
      { fill = "dim" })
  end })
end }
