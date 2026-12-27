-- A page that shows the model of the device.

local answer = ui.Text{ text = "", mono = true }

local function read()
  local out, reason = adbDeviceChannel.exec("getprop ro.product.model",
    { timeout = 3000 })
  answer:setText(out or ("No answer: " .. reason))
end

plugin.registerRailPage{
  id = "hello", title = "Hello", icon = "package",
  build = function(page)
    page:add(ui.Button{ text = "Read the model", onPressed = read })
    page:add(answer)
  end,
}
