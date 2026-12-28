-- A card on each mirror: a key, a shell command and a slider, with one option.

plugin.registerOption{
  key = "step", type = "integer", default = 5, min = 1, max = 50,
  title = "Brightness step",
  description = "The change of the brightness for each step of the slider.",
}

plugin.registerMirrorPluginCard{ build = function(card, scrcpyChannel)
  local keys = ui.GridLayout{ rows = 1, cols = 2 }
  -- A key of the mirror of this card: down on press, up on release.
  keys:at(1, 1, ui.IconButton{ icon = "volume-2", text = "Louder",
    onPressed = function() scrcpyChannel.key("VOLUME_UP", "down") end,
    onReleased = function() scrcpyChannel.key("VOLUME_UP", "up") end })
  -- A command on the device over ADB, on press.
  keys:at(1, 2, ui.IconButton{ icon = "sun", text = "Settings",
    onPressed = function()
      adbDeviceChannel.shell("am start -a android.settings.DISPLAY_SETTINGS")
    end })
  card:add(keys)

  card:add(ui.Slider{ min = 0, max = 10, step = 1, value = 5,
    onChanged = function(value)
      local level = math.floor(value) * options.get("step")
      adbDeviceChannel.shell("settings put system screen_brightness " .. level)
    end })
end }
