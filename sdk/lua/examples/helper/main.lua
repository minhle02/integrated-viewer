-- A page that sends one line of text to a helper, and shows the answer.
-- A helper of this kind is a program, so the page works on desktop only.

local answer = ui.Text{ text = "", mono = true }
local input = ui.TextField{ placeholder = "Text", width = 320 }

local function send()
  -- "<close>" ends the helper at the end of this function, also on an error.
  local h <close>, reason = helper.spawnProcess("python3", { "bin/helper.py" })
  if not h then
    answer:setText("No helper: " .. reason)
    return
  end
  h:write(input:getValue() .. "\n")
  h:closeInput()
  answer:setText(h:readLine() or "The helper gave no answer.")
  h:wait()
end

plugin.registerRailPage{
  id = "helper", title = "Helper", icon = "terminal",
  build = function(page)
    if system.platform == "web" then
      page:add(ui.Text{ text = "This example works on desktop only." })
      return
    end
    page:add(ui.Row{ input, ui.Button{ text = "Send", onPressed = send } })
    page:add(answer)
  end,
}
