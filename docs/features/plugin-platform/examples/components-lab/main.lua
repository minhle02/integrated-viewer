-- A rail page with each kind of component of a page. Each event prints a
-- line to the plugin's log (Settings, Extensions, Log).

local function said(what)
  return function(value) print(what .. ": " .. tostring(value)) end
end

local progress = ui.Progress{ value = 0.3, width = 240 }

plugin.registerRailPage{
  id = "lab",
  title = "Components",
  icon = "shapes",
  build = function(page)
    page:add(ui.Section{ title = "Text and actions",
      ui.Text{ text = "A title", size = "title" },
      ui.Text{ text = "Normal text that wraps when the page is narrow." },
      ui.Text{ text = "small, mono, teal", size = "small", mono = true,
               color = "teal" },
      ui.Row{
        ui.Button{ text = "Main", kind = "main", onPressed = said("main") },
        ui.Button{ text = "Normal", icon = "play",
                   onPressed = said("pressed"), onReleased = said("released") },
        ui.ToggleButton{ text = "Toggle", onChanged = said("toggle") },
        ui.Button{ text = "Off", enabled = false, tooltip = "Not enabled" },
      },
    })
    page:add(ui.Divider{})
    page:add(ui.Section{ title = "Values",
      ui.Row{
        ui.Checkbox{ text = "Checkbox", onChanged = said("checkbox") },
        ui.Switch{ text = "Switch", value = true, onChanged = said("switch") },
      },
      ui.Slider{ min = 0, max = 100, step = 5, value = 30,
        onChanged = function(value)
          progress:setValue(value / 100)
          print("slider: " .. value)
        end },
      ui.TextField{ placeholder = "Type, then Enter", onChanged = said("text"),
                    onEdit = said("edit") },
      ui.Row{
        ui.Dropdown{ choices = { "logcat", { value = "radio",
          label = "Radio log" }, "events" }, onChanged = said("dropdown") },
        ui.SegmentedControl{ choices = { "Day", "Week", "Month" },
                             onChanged = said("segments") },
      },
      ui.Row{ progress, ui.Progress{ width = 120 },
              ui.Text{ text = "busy", color = "dim" } },
    })
    page:add(ui.Divider{})
    page:add(ui.Section{ title = "Lists and tabs",
      ui.ListRow{ text = "A row", detail = "with a detail",
        onPressed = said("row") },
      ui.ListRow{ text = "A selected row", selected = true,
        ui.Button{ text = "Open", onPressed = said("open") } },
      ui.Tabs{ onChanged = said("tab"),
        { title = "First", content = ui.Text{ text = "The first tab." } },
        { title = "Second", content = ui.Column{
          ui.Text{ text = "The second tab." },
          ui.Row{ ui.Text{ text = "left" }, ui.Spacer{ grow = true },
                  ui.Text{ text = "right" } },
        } },
      },
    })
  end,
  onShow = function() print("shown") end,
  onHide = function() print("hidden") end,
}
