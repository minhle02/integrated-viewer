-- The CCP knob and the steering wheel of an Android Automotive car. The keys
-- go as the car's hardware sends them, through the car service, so they go to
-- the device, not to one mirror. The three keys under the knob go to the
-- mirror of the card.

-- A command on the device when the part is pressed.
local function on_press(command)
  return { onPressed = function() adbDeviceChannel.shell(command) end }
end

-- A key through the car service.
local function car_key(code)
  return on_press("cmd car_service inject-key " .. code)
end

local NUDGE = {
  up = 280, down = 281, left = 282, right = 283,               -- SYSTEM_NAVIGATION_*
  ["up-left"] = 268, ["down-left"] = 269,                      -- DPAD_UP_LEFT, ...
  ["up-right"] = 270, ["down-right"] = 271,
}

local function ccp_grid(channel)
  -- A key of the mirror: down on press, up on release.
  local function key_button(icon, text, key)
    return ui.IconButton{
      icon = icon, text = text,
      onPressed = function() channel.key(key, "down") end,
      onReleased = function() channel.key(key, "up") end,
    }
  end

  local knob = ui.RotaryControl{
    nudges = 8,
    center = car_key(23),                                      -- DPAD_CENTER
    rotate = {
      cw  = on_press("cmd car_service inject-rotary -c true"),
      ccw = on_press("cmd car_service inject-rotary -c false"),
    },
    nudge = {
      onPressed = function(direction)
        adbDeviceChannel.shell("cmd car_service inject-key " .. NUDGE[direction])
      end,
    },
  }
  local keys = ui.GridLayout{ rows = 1, cols = 3 }
  keys:at(1, 1, key_button("layout-grid",  "Apps",   "ALL_APPS"))
  keys:at(1, 2, key_button("search",       "Search", "SEARCH"))
  keys:at(1, 3, key_button("chevron-left", "Back",   "BACK"))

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
                                     onPressed = car_key(b[3]).onPressed })
  end
  return swhl
end

plugin.registerMirrorPluginCard{ build = function(card, scrcpyChannel)
  card:add(ccp_grid(scrcpyChannel))
  card:add(wheel_grid())
end }
