-- A rail page that lists the packages of the device. A filter field finds
-- them as you type. Each row can start the app or stop it.

local list = ui.Column{ gap = 2 }
local status = ui.Text{ text = "", color = "dim" }
local filter = ""
local packages = {}

local function show()
  list:clear()
  local shown = 0
  for _, name in ipairs(packages) do
    if filter == "" or name:find(filter, 1, true) then
      shown = shown + 1
      if shown <= 200 then
        list:add(ui.ListRow{ text = name, mono = true,
          ui.Button{ text = "Start", onPressed = function()
            adbDeviceChannel.shell("monkey -p " .. name .. " 1")
          end },
          ui.Button{ text = "Stop", onPressed = function()
            adbDeviceChannel.shell("am force-stop " .. name)
          end },
        })
      end
    end
  end
  local more = shown > 200 and " (the first 200 show)" or ""
  status:setText(shown .. " of " .. #packages .. " packages" .. more)
end

local function refresh()
  status:setText("Reading the packages…")
  local text, reason = adbDeviceChannel.exec("pm list packages",
    { timeout = 5000 })
  if not text then
    status:setText("No list: " .. reason)
    return
  end
  packages = {}
  for name in text:gmatch("package:([%w%._]+)") do
    packages[#packages + 1] = name
  end
  table.sort(packages)
  show()
end

plugin.registerRailPage{
  id = "apps",
  title = "Apps",
  icon = "package",
  build = function(page)
    page:add(ui.Row{
      ui.TextField{ placeholder = "Filter", width = 320,
        onEdit = function(text) filter = text; show() end },
      ui.Button{ text = "Refresh", icon = "refresh-cw", onPressed = refresh },
      status,
    })
    page:add(ui.Divider{})
    page:add(list)
    refresh()
  end,
}
