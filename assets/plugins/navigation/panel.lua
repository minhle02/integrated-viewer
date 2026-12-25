-- Back, Home and Recent apps: the navigation keys of any Android device.
-- Each key goes down on press and up on release, so a long press reaches the
-- device.
local keys = ui.GridLayout{ rows = 1, cols = 3 }
keys:at(0, 0, ui.IconButton{ icon = "chevron-left", text = "Back",    key = "BACK" })
keys:at(0, 1, ui.IconButton{ icon = "circle",       text = "Home",    key = "HOME" })
keys:at(0, 2, ui.IconButton{ icon = "square",       text = "Recents", key = "APP_SWITCH" })
panel.add(keys)
