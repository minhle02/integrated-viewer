-- Tools to test touch on the device. Copy this folder into the plugins folder
-- of the user to try it. This example does not ship with the app.
--
-- Hold 3 s: pick a point; a finger stays down on it for 3 s. The mouse stays
-- free, so a second touch can go with it.
-- Region: drag a rectangle; it stays on the overlay with its size.
-- Clear: takes out the shapes of this plugin.
-- The card shows where the mouse is, in display pixels.
--
-- The card of each mirror works on the overlay of that mirror, and its finger
-- goes to that mirror: through the channel that build gets.

local HOLD_MS = 3000

-- The global is the channel of the first mirror.
local firstMirror = scrcpyChannel

local function hold(overlay, channel)
  local x, y = overlay.selectPoint()
  if not x then
    return
  end
  overlay.circle(x, y, 24, { stroke = "accent", width = 2 })
  channel.touch("down", x, y, 1)
  -- The finger goes up also when the task ends early: a second press of the
  -- button, which is lit while the finger is down, cancels it.
  local lift <close> = setmetatable({}, { __close = function()
    channel.touch("up", x, y, 1)
    overlay.clear()
  end })
  task.sleep(HOLD_MS)
end

local function region(overlay)
  local box = overlay.selectRegion()
  if not box then
    return
  end
  overlay.rect(box.x, box.y, box.w, box.h, { stroke = "yellow", width = 2 })
  overlay.text(box.x, box.y + box.h + 4,
    string.format("%.0f x %.0f", box.w, box.h), { fill = "yellow" })
end

plugin.registerMirrorPluginCard{ build = function(card, channel)
  local overlay = channel == firstMirror and firstMirrorWindowsOverlay
    or secondMirrorWindowsOverlay
  local tools = ui.GridLayout{ rows = 1, cols = 3, title = "TOUCH LAB" }
  tools:at(1, 1, ui.IconButton{ icon = "hand", text = "Hold 3 s",
    onPressed = function() hold(overlay, channel) end })
  tools:at(1, 2, ui.IconButton{ icon = "square-dashed", text = "Region",
    onPressed = function() region(overlay) end })
  tools:at(1, 3, ui.IconButton{ icon = "eraser", text = "Clear",
    onPressed = function() overlay.clear() end })
  card:add(tools)

  card:add(ui.Custom{ width = 268, height = 20, draw = function(ui)
    local x, y = overlay.pointer()
    local text = x and string.format("Mouse: %.0f, %.0f", x, y) or "Mouse: -"
    ui.text(0, 2, text, { fill = "dim" })
  end })
end }

-- A rotation clears the overlay.
local function sized(name)
  return function(w, h)
    print(string.format("%s display: %d x %d", name, w, h))
  end
end
firstMirrorWindowsOverlay.onResize(sized("first"))
secondMirrorWindowsOverlay.onResize(sized("second"))
