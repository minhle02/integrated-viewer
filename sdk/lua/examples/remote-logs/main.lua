-- A page that opens the logs of a ticket from a server, in one of two ways:
--   Download        a helper writes the logs to temporary files, and the
--                   engine of the app reads them.
--   Read on server  the engine of the server reads the logs, and a helper
--                   carries its messages.
-- The server is sdk/python/examples/host.py. For your own server, change the
-- helpers: bin/remote.js is for the web, and bin/remote.py is for desktop. They
-- take the same commands and give the same lines:
--   names SERVER TICKET           "name NAME" for each log
--   link SERVER TICKET [NAME...]  "link URL", to download these logs as one
--                                 file, or all of them
--   download SERVER TICKET PATH [NAME...]
--                                 "share 0.42" at times, then "saved"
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

local function askLink(ticket, names)
  local link
  local ok, reason = run(function(word, rest)
    if word == "link" then
      link = rest
    end
  end, "link", ticket, table.unpack(names))
  return ok and link, reason or "the server gave no link"
end

-- The sources that are there, by button and ticket. The user can have many: each
-- is a root in the Files tab.
local sources = {}

-- Adds a source under a key. Gives nil and the reason if it cannot.
local function add(key, spec)
  local source, reason
  local closed = spec.onClosed
  spec.onClosed = function(how)
    if how ~= "replaced" and sources[key] == source then
      sources[key] = nil
    end
    if closed then
      closed(how)
    end
  end
  source, reason = logcat.addSource(spec)
  sources[key] = source
  return source, reason
end

-- Shows the log of a source that was added now.
local function show(key)
  local ok, reason = sources[key]:open()
  if not ok then
    sources[key]:remove()
    sources[key] = nil
  end
  return ok, reason
end

-- A name that each system takes for a file.
local function fileName(name)
  name = name:match("[^/]+$") or "log"
  name = name:gsub("[^%w%-_. ]", "_"):sub(1, 180)
  return name:match("%.log$") and name or name .. ".log"
end

-- Downloads stay for 3 days, also when the app starts again. But a file that is
-- there is not always complete. So storage has a note of each complete download,
-- such as "17 18|android-logs": the numbers of its files, and the ticket. The
-- app gives each file a folder with a number of its own.
local function numberOf(path)
  return path:match("(%d+)[/\\][^/\\]+$")
end

local function noteOf(files)
  return "download-" .. numberOf(files[1])
end

local function addDownload(ticket, files)
  return add("download " .. ticket, {
    title = ticket, files = files,
    onSave = function(saveStatus, wanted)
      local name = #wanted == 1 and wanted[1]:match("[^/\\]+$") or fileName(ticket)
      local saved, why = tempFiles.saveAs(wanted, name)
      if saved then
        saveStatus:done(saved)
      elseif why == "cancelled" then
        saveStatus:cancel()
      else
        saveStatus:fail(why or "the file cannot be saved")
      end
    end,
    onClosed = function(how)
      if how == "removed" then
        storage.set(noteOf(files), nil)  -- the app deletes the files itself
      end
    end,
  })
end

local function addEarlierDownloads()
  local pathOf = {}
  local paths = tempFiles.list() or {}
  for _, path in ipairs(paths) do
    pathOf[numberOf(path) or ""] = path
  end
  for _, path in ipairs(paths) do
    local note = storage.get("download-" .. (numberOf(path) or ""))
    local numbers, ticket = tostring(note):match("^([%d ]+)|(.+)$")
    if numbers and not sources["download " .. ticket] then
      local files, complete = {}, true
      for number in numbers:gmatch("%d+") do
        files[#files + 1] = pathOf[number]
        complete = complete and pathOf[number] ~= nil
      end
      if complete then
        addDownload(ticket, files)
      end
    end
  end
end

-- Writes each log to a temporary file. Gives the files, or nil and the reason.
local function fetchAll(ticket)
  local names, reason = askNames(ticket)
  if not names then
    return nil, reason
  end
  progress:setValue(0)
  local files = {}
  for index, name in ipairs(names) do
    local file, ok
    file, reason = tempFiles.create(fileName(name))
    if file then
      files[index] = file
      ok, reason = run(function(word, rest)
        if word == "share" then
          progress:setValue((index - 1 + (tonumber(rest) or 0)) / #names)
        end
      end, "download", ticket, file, name)
    end
    if not ok then
      for _, each in ipairs(files) do
        tempFiles.remove(each)
      end
      return nil, reason
    end
  end
  return files
end

local function download(ticket)
  local key = "download " .. ticket
  -- It is here already. To download it again, delete it in the Files tab.
  if sources[key] then
    return sources[key]:open()
  end
  local files, reason = fetchAll(ticket)
  if not files then
    return nil, reason
  end
  local ok
  ok, reason = addDownload(ticket, files)
  if ok then
    ok, reason = show(key)
  end
  if not ok then
    for _, file in ipairs(files) do
      tempFiles.remove(file)
    end
    return nil, reason
  end
  local numbers = {}
  for index, file in ipairs(files) do
    numbers[index] = numberOf(file)
  end
  storage.set(noteOf(files), table.concat(numbers, " ") .. "|" .. ticket)
  return true
end

local function readOnServer(ticket)
  local key = "server " .. ticket
  if sources[key] and sources[key]:open() then
    return true
  end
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
  added, reason = add(key, {
    title = ticket, files = names, engine = engine,
    onSave = function(saveStatus, wanted)
      -- The browser gets the file from the server, so this plugin does not
      -- know when the download ends.
      local link, lost = askLink(ticket, wanted)
      if not link then
        saveStatus:fail(lost)
        return
      end
      local ok, why = system.openUrl(link)
      if ok then
        saveStatus:done()
      else
        saveStatus:fail(why or "blocked")
      end
    end,
    onClosed = function(how)
      if how == "lost" then
        status:setText("The connection to the server is lost. Open the ticket again.")
      end
    end,
  })
  if not added then
    return nil, reason
  end
  return show(key)
end

local buttons = {}
local busy = false

local function setBusy(now)
  busy = now
  progress:setVisible(now)
  for _, button in ipairs(buttons) do
    button:setEnabled(not now)
  end
end

-- Opens the ticket in the field, in one of the two ways. One at a time. Gives
-- true if its log shows; if not, the page has the reason.
local function openTicket(open, doing)
  local ticket = tostring(ticketField:getValue()):match("^%s*(.-)%s*$")
  if ticket == "" then
    status:setText("Type a ticket first.")
    return false
  end
  setBusy(true)
  progress:setValue(nil)
  status:setText(doing)
  local ok, reason = open(ticket)
  status:setText(ok and "" or "Not opened: " .. tostring(reason))
  setBusy(false)
  return ok
end

local function openOnServer()
  return openTicket(readOnServer, "Asking the server…")
end

plugin.registerRailPage{
  id = "tickets", title = "Tickets", icon = "ticket",
  build = function(page)
    buttons = {
      ui.Button{ text = "Download", icon = "download", kind = "main",
        enabled = not busy,
        onPressed = function() openTicket(download, "Downloading…") end },
      ui.Button{ text = "Read on server", icon = "server",
        enabled = not busy, onPressed = openOnServer },
    }
    page:add(ui.Row{ ticketField, buttons[1], buttons[2] })
    page:add(progress)
    page:add(status)
  end,
}

plugin.onStart(function()
  addEarlierDownloads()
  -- On the web, a link to the viewer can name a ticket: host.js of the site
  -- gives it. Any person can make such a link, so the server must check that
  -- the user may open the ticket.
  if plugin.args.ticket then
    ticketField:setValue(plugin.args.ticket)
    if not openOnServer() then
      plugin.showRailPage("tickets")
    end
  end
end)
