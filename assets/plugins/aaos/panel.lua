-- The CCP knob and the steering wheel of an Android Automotive car. The keys
-- go as the car's hardware sends them, through the car service, so they go to
-- the device, not to one mirror. The three keys under the knob go to the
-- mirror of the card.

-- A key through the car service.
local function car_key(code)
  return { shell = "cmd car_service inject-key " .. code }
end

local NUDGE = {
  up = 280, down = 281, left = 282, right = 283,               -- SYSTEM_NAVIGATION_*
  ["up-left"] = 268, ["down-left"] = 269,                      -- DPAD_UP_LEFT, ...
  ["up-right"] = 270, ["down-right"] = 271,
}

local function ccp_grid()
  local knob = ui.RotaryControl{
    nudges = 8,
    center = car_key(23),                                      -- DPAD_CENTER
    rotate = {
      cw  = { shell = "cmd car_service inject-rotary -c true" },
      ccw = { shell = "cmd car_service inject-rotary -c false" },
    },
    nudge = function(direction, pressed)
      if pressed then
        adbDeviceChannel.shell("cmd car_service inject-key " .. NUDGE[direction])
      end
    end,
  }
  local keys = ui.GridLayout{ rows = 1, cols = 3 }
  keys:at(1, 1, ui.IconButton{ icon = "layout-grid",  text = "Apps",   key = "ALL_APPS" })
  keys:at(1, 2, ui.IconButton{ icon = "search",       text = "Search", key = "SEARCH" })
  keys:at(1, 3, ui.IconButton{ icon = "chevron-left", text = "Back",   key = "BACK" })

  local ccp = ui.GridLayout{ rows = 2, cols = 1, title = "CCP KNOB" }
  ccp:at(1, 1, knob)
  ccp:at(2, 1, keys)
  return ccp
end

local BUTTONS = {
  { "phone",        "Call",  5 },   { "circle-check", "OK",    23 },
  { "rewind",       "Seek",  88 },  { "fast-forward", "Track", 87 },
  { "volume-2",     "Vol+",  24 },  { "volume-1",     "Vol-",  25 },
  { "mic",          "Voice", 231 }, { "volume-x",     "Mute",  164 },
}

local function wheel_grid()
  local swhl = ui.GridLayout{ rows = 2, cols = 4, title = "SWHL" }
  for i, b in ipairs(BUTTONS) do
    local row, col = (i - 1) // 4 + 1, (i - 1) % 4 + 1
    swhl:at(row, col, ui.IconButton{ icon = b[1], text = b[2],
                                     shell = "cmd car_service inject-key " .. b[3] })
  end
  return swhl
end

plugin.registerMirrorPluginCard{ build = function(card)
  card:add(ccp_grid())
  card:add(wheel_grid())
end }
