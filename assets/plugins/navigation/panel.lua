-- Back, Home and Recent apps: the navigation keys of any Android device.
-- Each key goes down on press and up on release, so a long press reaches the
-- device. The keys go to the mirror of the card.
plugin.registerMirrorPluginCard{ build = function(card)
  local keys = ui.GridLayout{ rows = 1, cols = 3 }
  keys:at(1, 1, ui.IconButton{ icon = "chevron-left", text = "Back",    key = "BACK" })
  keys:at(1, 2, ui.IconButton{ icon = "circle",       text = "Home",    key = "HOME" })
  keys:at(1, 3, ui.IconButton{ icon = "square",       text = "Recents", key = "APP_SWITCH" })
  card:add(keys)
end }
