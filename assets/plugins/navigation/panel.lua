-- Back, Home and Recent apps: the navigation keys of any Android device.
-- Each key goes down on press and up on release, so a long press reaches the
-- device. The keys go to the mirror of the card.
plugin.registerMirrorPluginCard{ build = function(card, channel)
  local function key_button(icon, text, key)
    return ui.IconButton{
      icon = icon, text = text,
      onPressed = function() channel.key(key, "down") end,
      onReleased = function() channel.key(key, "up") end,
    }
  end
  local keys = ui.GridLayout{ rows = 1, cols = 3 }
  keys:at(1, 1, key_button("chevron-left", "Back",    "BACK"))
  keys:at(1, 2, key_button("circle",       "Home",    "HOME"))
  keys:at(1, 3, key_button("square",       "Recents", "APP_SWITCH"))
  card:add(keys)
end }
