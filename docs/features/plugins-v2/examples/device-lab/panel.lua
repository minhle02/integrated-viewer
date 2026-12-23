-- Streams and assets of plugin API 2. Copy this folder into the plugins folder
-- of the user to try it. This example does not ship with the app.
--
-- Touches: runs getevent on the device, and counts the touches that it sees.
-- Press it again to stop.
-- Push: copies data/hello.txt to /data/local/tmp, then reads it back with cat.
-- Read: shows the first line of data/hello.txt.
-- The card shows the last result.

local result = "-"

local function show(text)
  result = text
  print(text)
end

local watching = nil

local function touches()
  if watching then
    watching:cancel()  -- its <close> ends getevent
    watching = nil
    show("Touches: stopped")
    return
  end
  watching = task.spawn(function()
    local p <close>, why, message = dev.spawn("getevent -lt")
    if not p then
      show("Touches: " .. why .. " " .. (message or ""))
      return
    end
    show("Touches: 0")
    local count = 0
    for line in p.stdout:lines() do
      if line:find("BTN_TOUCH%s+DOWN") then
        count = count + 1
        show("Touches: " .. count)
      end
    end
    show("Touches: getevent ended")
    watching = nil
  end)
end

local function push()
  local path = "/data/local/tmp/iv-hello.txt"
  local ok, why, message = dev.push("data/hello.txt", path)
  if not ok then
    show("Push: " .. why .. " " .. (message or ""))
    return
  end
  local text, reason = dev.exec("cat " .. path)
  show("Push: " .. (text and text:gsub("%s+$", "") or reason))
end

local function read()
  local bytes, why = assets.read("data/hello.txt")
  show("Read: " .. (bytes and bytes:match("[^\n]*") or why))
end

local tools = ui.GridLayout{ rows = 1, cols = 3, title = "DEVICE LAB" }
tools:at(0, 0, ui.IconButton{ icon = "activity", text = "Touches",
  onPressed = touches })
tools:at(0, 1, ui.IconButton{ icon = "upload", text = "Push", onPressed = push })
tools:at(0, 2, ui.IconButton{ icon = "file-text", text = "Read",
  onPressed = read })
panel.add(tools)

panel.add(ui.Custom{ width = 268, height = 20, draw = function(ui)
  ui.text(0, 2, result, { fill = "dim" })
end })
