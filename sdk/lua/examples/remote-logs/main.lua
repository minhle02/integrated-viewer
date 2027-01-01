-- A page that opens the logs of a ticket from a server, in one of two ways:
--   Download        a helper writes the logs to a temporary file, and the
--                   engine of the app reads it.
--   Read on server  the engine of the server reads the logs, and a helper
--                   carries its messages.
-- The server is sdk/python/examples/host.py. For your own server, change the
-- helpers: bin/remote.js is for the web, and bin/remote.py is for desktop. They
-- take the same commands and give the same lines:
--   names SERVER TICKET           "name NAME" for each log
--   link SERVER TICKET            "link URL", to download all logs as one file
--   download SERVER TICKET PATH   "share 0.42" at times, then "saved"
--   engine SERVER                 the messages of the engine, as bytes
-- When a command fails, its last line is "error WHY".

plugin.registerOption{
  key = "server", type = "string", default = "", title = "Server",
  description = "Such as https://logs.example.com. Empty: the site of this "
    .. "page, or http://localhost:8765 on desktop.",
}

local DEFAULT_SERVER = system.platform == "web" and "" or "http://localhost:8765"

local status = ui.Text{ text = "", color = "dim" }
local progress = ui.Progress{ value = 0, visible = false, width = 320 }
local ticketField = ui.TextField{ placeholder = "Ticket", width = 320 }

-- Starts the helper of this platform with a command.
local function start(command, ...)
  local server = tostring(options.get("server"))
  local args = { command, server ~= "" and server or DEFAULT_SERVER, ... }
  if helper.spawnWorker then
    return helper.spawnWorker("bin/remote.js", args)
  end
  local python = system.platform == "windows" and "python" or "python3"
  return helper.spawnProcess(python, { "bin/remote.py", table.unpack(args) })
end

-- Runs a command to its end. Each line goes to onLine as a word and the rest.
-- Gives true, or nil and the reason.
local function run(onLine, command, ...)
  local h <close>, reason, message = start(command, ...)
  if not h then
    return nil, message or reason
  end
  for line in h:lines() do
    local word, rest = line:match("^(%S+) ?(.*)$")
    if word == "error" then
      return nil, rest
    elseif word then
      onLine(word, rest)
    end
  end
  if h:wait() ~= 0 then
    return nil, "the helper failed: see the log of the plugin"
  end
  return true
end

local function askNames(ticket)
  local names = {}
  local ok, reason = run(function(word, rest)
    if word == "name" then
      names[#names + 1] = rest
    end
  end, "names", ticket)
  if not ok then
    return nil, reason
  end
  if #names == 0 then
    return nil, "the ticket has no logs"
  end
  return names
end

local function askLink(ticket)
  local link
  local ok, reason = run(function(word, rest)
    if word == "link" then
      link = rest
    end
  end, "link", ticket)
  return ok and link, reason or "the server gave no link"
end

-- The temporary file of the log that this plugin added last. A file that no
-- plugin removes goes away after 3 days.
local source, path

local function drop()
  if source then
    source:remove()
    source = nil
  end
  if path then
    tempFiles.remove(path)
    path = nil
  end
end

-- Shows a new source in place of the last one. Gives nil and the reason if it
-- cannot.
local function show(spec)
  local added, reason = logcat.addSource(spec)
  if not added then
    return nil, reason
  end
  local ok
  ok, reason = added:open()
  if not ok then
    added:remove()
    return nil, reason
  end
  return added
end

local function download(ticket)
  local file, reason = tempFiles.create("log.txt")
  if not file then
    return nil, reason
  end
  progress:setValue(0)
  local ok
  ok, reason = run(function(word, rest)
    if word == "share" then
      progress:setValue(tonumber(rest) or 0)
    end
  end, "download", ticket, file)
  local added
  if ok then
    added, reason = show{
      title = ticket, files = { file },
      onSave = function(saveStatus)
        local name, why = tempFiles.saveAs({ file }, "log.txt")
        if name then
          saveStatus:done(name)
        elseif why == "cancelled" then
          saveStatus:cancel()
        else
          saveStatus:fail(why)
        end
      end,
    }
  end
  if not added then
    tempFiles.remove(file)
    return nil, reason
  end
  drop()
  source, path = added, file
  return true
end

local function readOnServer(ticket)
  local names, reason = askNames(ticket)
  if not names then
    return nil, reason
  end
  -- "<close>" ends the helper if the app did not take it.
  local engine <close>, why, message = start("engine")
  if not engine then
    return nil, message or why
  end
  local added
  added, reason = show{
    title = ticket, files = names, engine = engine,
    onSave = function(saveStatus)
      -- The browser gets the file from the server, so this plugin does not
      -- know when the download ends.
      local link, why = askLink(ticket)
      if not link then
        saveStatus:fail(why)
        return
      end
      local ok, refusal = system.openUrl(link)
      if ok then
        saveStatus:done()
      else
        saveStatus:fail(refusal or "blocked")
      end
    end,
    onClosed = function(how)
      if how == "lost" then
        status:setText("The connection to the server is lost. Open the ticket again.")
      end
    end,
  }
  if not added then
    return nil, reason
  end
  drop()
  source = added
  return true
end

local buttons = {}

-- What a button does with the ticket. One at a time.
local function opens(open, doing)
  return function()
    local ticket = tostring(ticketField:getValue()):match("^%s*(.-)%s*$")
    if ticket == "" then
      status:setText("Type a ticket first.")
      return
    end
    for _, button in ipairs(buttons) do
      button:setEnabled(false)
    end
    progress:setValue(nil)
    progress:setVisible(true)
    status:setText(doing)
    local ok, reason = open(ticket)
    status:setText(ok and "" or "Not opened: " .. tostring(reason))
    progress:setVisible(false)
    for _, button in ipairs(buttons) do
      button:setEnabled(true)
    end
  end
end

plugin.registerRailPage{
  id = "tickets", title = "Tickets", icon = "ticket",
  build = function(page)
    buttons = {
      ui.Button{ text = "Download", icon = "download", kind = "main",
        onPressed = opens(download, "Downloading…") },
      ui.Button{ text = "Read on server", icon = "server",
        onPressed = opens(readOnServer, "Asking the server…") },
    }
    page:add(ui.Row{ ticketField, buttons[1], buttons[2] })
    page:add(progress)
    page:add(status)
  end,
}
