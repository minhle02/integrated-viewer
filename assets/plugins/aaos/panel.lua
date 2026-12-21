-- Keys as the car's hardware sends them, through the car service.
local function car_key(code)
  return { shell = "cmd car_service inject-key " .. code }
end

local NUDGE = {
  up = 280, down = 281, left = 282, right = 283,               -- SYSTEM_NAVIGATION_*
  ["up-left"] = 268, ["down-left"] = 269,                      -- DPAD_UP_LEFT, ...
  ["up-right"] = 270, ["down-right"] = 271,
}

local knob = ui.RotaryControl{
  nudges = 8,
  center = car_key(23),                                        -- DPAD_CENTER
  rotate = {
    cw  = { shell = "cmd car_service inject-rotary -c true" },
    ccw = { shell = "cmd car_service inject-rotary -c false" },
  },
  nudge = function(dev, direction, pressed)
    if pressed then dev.shell("cmd car_service inject-key " .. NUDGE[direction]) end
  end,
}

local keys = ui.GridLayout{ rows = 1, cols = 3 }
keys:at(0, 0, ui.IconButton{ icon = "layout-grid",  text = "Apps",   key = "ALL_APPS" })
keys:at(0, 1, ui.IconButton{ icon = "search",       text = "Search", key = "SEARCH" })
keys:at(0, 2, ui.IconButton{ icon = "chevron-left", text = "Back",   key = "BACK" })

local ccp = ui.GridLayout{ rows = 2, cols = 1, title = "CCP KNOB" }
ccp:at(0, 0, knob)
ccp:at(1, 0, keys)

local swhl = ui.GridLayout{ rows = 2, cols = 4, title = "SWHL" }
local BUTTONS = {
  { "phone",        "Call",  5 },   { "circle-check", "OK",    23 },
  { "rewind",       "Seek",  88 },  { "fast-forward", "Track", 87 },
  { "volume-2",     "Vol+",  24 },  { "volume-1",     "Vol-",  25 },
  { "mic",          "Voice", 231 }, { "volume-x",     "Mute",  164 },
}
for i, b in ipairs(BUTTONS) do
  local row, col = (i - 1) // 4, (i - 1) % 4
  swhl:at(row, col, ui.IconButton{ icon = b[1], text = b[2],
                                   shell = "cmd car_service inject-key " .. b[3] })
end

panel.add(ccp)
panel.add(swhl)
