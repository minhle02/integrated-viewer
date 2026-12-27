-- A rail page that starts helpers: a helper that gives back frames (a Python
-- program on desktop, a Worker on the web), and a shell script on desktop. The
-- error output of each goes to the plugin log (Settings, Extensions, Log).

local status = ui.Text{ text = "", mono = true }
local lines = ui.Column{ gap = 2 }

local function say(text)
  lines:add(ui.Text{ text = text, mono = true, size = "small" })
end

-- A frame: [u32 length, little-endian] [u8 kind] [payload].
local function sendFrame(h, kind, payload)
  return h:write(string.pack("<I4B", #payload, kind) .. payload)
end

local function receiveFrame(h)
  local head = h:readExactly(5)
  if not head then return nil end
  local length, kind = string.unpack("<I4B", head)
  if length == 0 then return kind, "" end
  return kind, h:readExactly(length)
end

local function startEcho()
  local h, reason, message
  if helper.spawnProcess then
    h, reason, message = helper.spawnProcess("python3", { "bin/echo.py" })
  else
    h, reason, message = helper.spawnWorker("bin/echo-worker.js", { "lab" })
  end
  if not h then
    status:setText("No helper: " .. reason .. " " .. (message or ""))
  end
  return h
end

local function ping()
  local h <close> = startEcho()
  if not h then return end
  sendFrame(h, 1, "hello helper")
  local kind, payload = receiveFrame(h)
  say("ping: kind " .. tostring(kind) .. ", " .. tostring(payload))
  h:closeInput()
  say("ping: exit " .. tostring(h:wait()))
end

-- 64 frames of 64 KB each way, in turns.
local function speed()
  local h <close> = startEcho()
  if not h then return end
  local piece = string.rep("x", 65536)
  local start = task.now()
  for _ = 1, 64 do
    sendFrame(h, 7, piece)
    local _, payload = receiveFrame(h)
    if not payload then say("speed: the helper ended") return end
  end
  local took = math.max(task.now() - start, 1)
  local megabits = 2 * 64 * 65536 * 8 / 1e6
  say(string.format("speed: 8 MB in %d ms, %.0f Mbit/s", took,
                    megabits / (took / 1000)))
  h:closeInput()
  h:wait()
end

local function script()
  local h, reason, message = helper.spawnProcess("bin/hello.sh", {},
    { env = { LAB_NAME = "helper-lab" } })
  if not h then
    say("script: " .. reason .. " " .. (message or ""))
    return
  end
  for line in h:lines() do say("script: " .. line) end
  say("script: exit " .. tostring(h:wait()))
end

local function missing()
  local _, reason, message = helper.spawnProcess("iv-no-such-tool")
  say("missing: " .. tostring(reason) .. ": " .. tostring(message))
end

plugin.registerRailPage{
  id = "lab",
  title = "Helpers",
  icon = "terminal",
  build = function(page)
    local row = ui.Row{
      ui.Button{ text = "Ping", onPressed = ping },
      ui.Button{ text = "Speed", onPressed = speed },
    }
    if helper.spawnProcess then  -- desktop
      row:add(ui.Button{ text = "Script", onPressed = script })
      row:add(ui.Button{ text = "Missing", onPressed = missing })
    end
    row:add(ui.Button{ text = "Clear", onPressed = function() lines:clear() end })
    row:add(status)
    page:add(row)
    page:add(ui.Divider{})
    page:add(lines)
  end,
}
