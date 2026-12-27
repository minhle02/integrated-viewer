-- A steering wheel of a vendor that takes its buttons as bytes in a device
-- file. Each button writes two bytes when it goes down and two when it goes up:
-- the button's number, then 1 for down or 0 for up.
--
-- The file name, /dev/vcs_simulator_rx, and the bytes are the vendor's. Change
-- them to match the device. This example does not ship with the app.
local DEVICE_FILE = "/dev/vcs_simulator_rx"

-- Runs printf on the device, with the two bytes in octal.
local function write_bytes(number, state)
  adbDeviceChannel.shell(string.format("printf '\\%03o\\%03o' > %s", number,
                                       state, DEVICE_FILE))
end

-- A button that writes on press, and again on release.
local function wheel_button(icon, text, number)
  return ui.IconButton{
    icon = icon,
    text = text,
    onPressed = function() write_bytes(number, 1) end,
    onReleased = function() write_bytes(number, 0) end,
  }
end

plugin.registerMirrorPluginCard{ build = function(card)
  local wheel = ui.GridLayout{ rows = 2, cols = 3, title = "VENDOR WHEEL" }
  wheel:at(1, 1, wheel_button("phone", "Call", 1))
  wheel:at(1, 2, wheel_button("mic", "Voice", 2))
  wheel:at(1, 3, wheel_button("volume-x", "Mute", 3))
  wheel:at(2, 1, wheel_button("volume-1", "Vol-", 4))
  wheel:at(2, 2, wheel_button("volume-2", "Vol+", 5))
  wheel:at(2, 3, wheel_button("fast-forward", "Next", 6))
  card:add(wheel)
end }
