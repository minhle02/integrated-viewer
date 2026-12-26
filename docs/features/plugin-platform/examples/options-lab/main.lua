-- One option of each type on the settings page, and a log line for each
-- change. Open Settings, then Extensions, then Log on the row of this plugin.

plugin.registerOption{
  key = "greeting", type = "string", default = "hello",
  title = "Greeting", description = "A word that the log shows at each change.",
}
plugin.registerOption{
  key = "bitrate", type = "integer", default = 8, min = 1, max = 40,
  title = "Video bit rate", description = "Mbit/s. Try 99: the field turns red.",
}
plugin.registerOption{
  key = "scale", type = "number", default = 1.0, min = 0.25, max = 4,
  title = "Scale", description = "A number with a fraction, such as 1.5.",
}
plugin.registerOption{
  key = "verbose", type = "boolean", default = false,
  title = "Verbose", description = "Logs the value of each option at each change.",
}
plugin.registerOption{
  key = "output", type = "choice", default = "commands",
  title = "Output", description = "What a recording keeps.",
  choices = { { value = "commands", label = "Commands only" },
              { value = "all", label = "Whole output" }, "none" },
}

options.onChanged(function(key, value)
  print(options.get("greeting") .. ": " .. key .. " is " .. tostring(value))
  if options.get("verbose") then
    for _, each in ipairs({ "greeting", "bitrate", "scale", "verbose", "output" }) do
      print("  " .. each .. " = " .. tostring(options.get(each)))
    end
  end
end)

-- options.set keeps a value with no onChanged: each start counts itself.
task.spawn(function()
  options.set("greeting", "hello")
  print("started; bit rate " .. options.get("bitrate"))
end)
