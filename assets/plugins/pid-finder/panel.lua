-- PIDs and TIDs by name. The user types a part of a tag or a package in the
-- PID field, or of a tag in the TID field, and picks it: the numbers take the
-- place of the name.
--
-- A tag is exact: each of its lines has its PID and its TID. A package is a
-- guess: it comes from the lines "Start proc <PID>:<process>" of the log.
--
-- The panel lists the processes with the most lines. A double click adds the
-- PID of one to the quick filter. Its search field looks through all of them.

local START_LINES = 10000   -- the most that one findLines gives
local MOST_NAMES = 20000    -- the most that one fuzzy.match takes
local MOST_HITS = 1000      -- the most that one fuzzy.match gives
local PAUSE = 5000          -- ms between two reads of a log that grows
local PROCESSES = 20        -- how many the panel lists
local LOOK = 1000           -- ms between two looks of the panel at the log
local SHARE = 20            -- the panel waits so many times as long as a read

plugin.registerOption{
  key = "rows", type = "integer", default = 20, min = 5, max = 50,
  title = "Suggestions",
  description = "How many names the PID field and the TID field show at most.",
}

-- What each field finds. `known` is what the last read of the log gave: nil
-- before the first one, and when there is no log.
local SOURCES = {
  pid = { unit = "PID", count = logcat.countLinesByTagAndPid, packages = true,
          hint = "Type a tag or a package to find its PIDs",
          none = "No tag or package matches" },
  tid = { unit = "TID", count = logcat.countLinesByTagAndTid, packages = false,
          hint = "Type a tag to find its TIDs",
          none = "No tag matches" },
}

-- Texts ---------------------------------------------------------------------

-- 48522 --> "48,522"
local function grouped(number)
  local text = tostring(number):reverse():gsub("(%d%d%d)", "%1,"):reverse()
  return (text:gsub("^,", ""))
end

local function counted(number, unit)
  return grouped(number) .. " " .. unit .. (number == 1 and "" or "s")
end

-- { 1320, 2201 } --> "^1320$|^2201$": whole numbers only
local function pattern_of(ids)
  local parts = {}
  for i, id in ipairs(ids) do parts[i] = "^" .. id .. "$" end
  return table.concat(parts, "|")
end

-- A text that must not apply while the user types: with a name in it, or with
-- an empty part beside a "|", which matches every line.
local function is_unfinished(text)
  return text:find("%a") or text:find("^|") or text:find("|$")
    or text:find("||", 1, true) or text:find("(|", 1, true)
    or text:find("|)", 1, true)
end

-- The log -------------------------------------------------------------------

-- The packages of the log, in the order of their first start:
-- names, and the PIDs of each one. nil and the reason if there is no answer.
local function read_packages()
  local lines, reason, message = logcat.findLines{
    tag = "^ActivityManager$", message = "^Start proc ", limit = START_LINES }
  if not lines then return nil, reason, message end
  local names, ids, seen = {}, {}, {}
  for _, line in ipairs(lines) do
    local pid, process = line.message:match("^Start proc (%d+):([^/%s]+)")
    -- com.foo:remote is a process of com.foo.
    local name = process and process:match("^[^:]+")
    if name then
      if not seen[name] then
        seen[name] = {}
        names[#names + 1] = name
        ids[#names] = seen[name]
      end
      local of_name = seen[name]
      pid = math.tointeger(tonumber(pid))
      if pid and not of_name[-pid] then
        of_name[-pid] = true          -- a mark; the list itself is from 1
        of_name[#of_name + 1] = pid
      end
    end
  end
  return { names = names, ids = ids, cut = lines.cut }
end

local function read(source)
  local tags, reason, message = source.count()
  if not tags then return nil, reason, message end
  local packages = { names = {}, ids = {}, cut = false }
  if source.packages then
    -- After the counts: while they are current, so are the packages.
    local found
    found, reason, message = read_packages()
    if not found then return nil, reason, message end
    packages = found
  end
  local names, lines_of, most_of, tag_of = {}, {}, {}, {}
  for i, tag in ipairs(tags) do
    if i <= MOST_NAMES then names[i] = tag.tag end
    for at, id in ipairs(tag.ids) do
      local lines = tag.idLines[at]
      lines_of[id] = (lines_of[id] or 0) + lines
      if lines > (most_of[id] or 0) then
        most_of[id], tag_of[id] = lines, i
      end
    end
  end
  return { tags = tags, tag_names = names, packages = packages,
           lines_of = lines_of, tag_of = tag_of }
end

local FAILURES = { ["no log"] = "There is no log to read yet" }

-- What shows a source again after a read of the log. Set below.
local after_read

-- Reads the log if it changed, one at a time for each source. at_once: with no
-- pause after the read before.
local function refresh(source, at_once)
  if source.busy or (source.known and logcat.isCurrent(source.known.tags)) then
    return
  end
  source.busy = true
  if source.known and not at_once then
    local left = source.read_at + PAUSE - task.now()
    if left > 0 then task.sleep(left) end
  end
  local started = task.now()
  -- Two reads of a log with so many tags would take too much memory.
  if source.known and #source.known.tags > MOST_NAMES then source.known = nil end
  local known, reason, message
  repeat
    known, reason, message = read(source)
  until reason ~= "closed"            -- another log opened: read that one
  source.known = known
  source.failure = nil
  if not known then
    source.failure = FAILURES[reason]
      or ("The log cannot be read: " .. (message or reason or ""))
  end
  source.read_at = task.now()
  source.took = source.read_at - started
  source.busy = false
  after_read(source)
end

-- The rows ------------------------------------------------------------------

-- The names that match, the best first, and whether the first one is the word
-- itself: the full name comes before the others.
local function hits_of(word, names)
  local hits = fuzzy.match(word, names, MOST_HITS)
  for i, hit in ipairs(hits) do
    if names[hit.index]:lower() == word:lower() then
      table.insert(hits, 1, table.remove(hits, i))
      return hits, true
    end
  end
  return hits, false
end

-- Puts whole numbers in place of the word. A "^" and a "$" beside it are a
-- part of each number already.
local function put(field, ids)
  local from, to = field.word.from, field.word.to
  if field.text:sub(from - 1, from - 1) == "^" then from = from - 1 end
  if field.text:sub(to + 1, to + 1) == "$" then to = to + 1 end
  field:replace(from, to, pattern_of(ids))
end

local function name_row(name, hit, ids, detail)
  return { text = name, marks = hit.marks, guess = hit.distance > 0,
           detail = detail,
           onPicked = function(field) put(field, ids) end }
end

-- One row for each number of a full name.
local function add_id_rows(rows, ids, lines, most)
  for i = 1, math.min(#ids, most) do
    rows[#rows + 1] = { text = tostring(ids[i]), indent = true,
                        detail = counted(lines(i), "line"),
                        onPicked = function(field) put(field, { ids[i] }) end }
  end
end

-- How many rows the numbers of a full name take.
local function id_rows(hits, is_full, ids_at, most)
  local count = is_full and #ids_at(hits[1].index) or 0
  return count > 1 and math.min(count, most) or 0
end

local function show(field)
  local source, word = SOURCES[field.name], field.word.text
  if not word:find("%a") then
    return field:showSuggestions({}, { note = word == "" and source.hint or nil })
  end
  local known = source.known
  if not known then
    return field:showSuggestions({}, { note = source.failure or "Reading the log…" })
  end

  local tags, packages = known.tags, known.packages
  local function tag_ids(i) return tags[i].ids end
  local function package_ids(i) return packages.ids[i] end
  local tag_hits, tag_full = hits_of(word, known.tag_names)
  local package_hits, package_full = hits_of(word, packages.names)

  -- The numbers of a full name take a quarter of the rows at most. Tags and
  -- packages share the others: each has a half, and more if the other needs less.
  local most = options.get("rows")
  local tag_id_rows = id_rows(tag_hits, tag_full, tag_ids, most // 4)
  local package_id_rows = id_rows(package_hits, package_full, package_ids,
                                   most // 4)
  local room = most - tag_id_rows - package_id_rows
  local package_count = math.min(#package_hits,
                                 math.max(room // 2, room - #tag_hits))
  local tag_count = math.min(#tag_hits, room - package_count)

  local tag_rows, package_rows = {}, {}
  for i = 1, tag_count do
    local hit = tag_hits[i]
    local tag = tags[hit.index]
    tag_rows[#tag_rows + 1] = name_row(tag.tag, hit, tag.ids,
      counted(#tag.ids, source.unit) .. " · " .. counted(tag.lines, "line"))
    if i == 1 and tag_id_rows > 0 then
      add_id_rows(tag_rows, tag.ids,
                  function(at) return tag.idLines[at] end, tag_id_rows)
    end
  end
  for i = 1, package_count do
    local hit = package_hits[i]
    local ids = package_ids(hit.index)
    package_rows[#package_rows + 1] = name_row(packages.names[hit.index], hit,
      ids, counted(#ids, source.unit))
    if i == 1 and package_id_rows > 0 then
      add_id_rows(package_rows, ids,
                  function(at) return known.lines_of[ids[at]] or 0 end,
                  package_id_rows)
    end
  end

  local groups, notes = {}, {}
  if #tag_rows > 0 then
    groups[#groups + 1] = { heading = "Tags", rows = tag_rows }
  end
  if #package_rows > 0 then
    groups[#groups + 1] = {
      heading = 'Packages, from "Start proc" lines (a guess)',
      rows = package_rows }
  end
  local shown, total = tag_count + package_count, #tag_hits + #package_hits
  if total == 0 then
    notes[1] = source.none
  elseif shown < total then
    local more = (#tag_hits == MOST_HITS or #package_hits == MOST_HITS)
    notes[1] = ("%d of %s%s match. Type more to narrow."):format(
      shown, grouped(total), more and " or more" or "")
  end
  if packages.cut then
    notes[#notes + 1] = ("Only the first %s starts of processes are known."):format(
      grouped(START_LINES))
  end
  return field:showSuggestions(groups, { note = #notes > 0
    and table.concat(notes, " ") or nil })
end

-- The field that the user edits. An older one shows nothing.
local latest

plugin.registerLogcatFieldListener{
  fields = { "pid", "tid" },
  onEdit = function(field)
    -- Before any wait, or the pause in typing applies the text.
    if is_unfinished(field.text) then field:holdApply() end
    latest = field
    show(field)
    if field.word.text:find("%a") then
      local source = SOURCES[field.name]
      task.spawn(function() refresh(source) end)
    end
  end,
}

-- The panel -----------------------------------------------------------------

-- Its components, from the first time that it opens.
local state, list
-- What the user typed in its search field.
local search = ""

local function add_to_filter(pid)
  local part = pattern_of({ pid })
  local now = logcat.quickFilter().pid or ""
  if ("|" .. now .. "|"):find("|" .. part .. "|", 1, true) then return end
  local bar = (now == "" or now:sub(-1) == "|") and "" or "|"
  logcat.setQuickFilter{ pid = now .. bar .. part }
end

-- All processes, the one with the most lines first: their PIDs, their names, and
-- the names as the panel shows them. The name is the package, or else the tag
-- with the most lines, if the log does not have the start of the process. An
-- ended process can give its PID to a new one: the last package has it.
local function processes_of(known)
  if known.processes then return known.processes end
  local package_of = {}
  for i, ids in ipairs(known.packages.ids) do
    for _, id in ipairs(ids) do package_of[id] = known.packages.names[i] end
  end
  local pids, names, shown = {}, {}, {}
  for id in pairs(known.lines_of) do pids[#pids + 1] = id end
  table.sort(pids, function(a, b)
    local of_a, of_b = known.lines_of[a], known.lines_of[b]
    if of_a ~= of_b then return of_a > of_b end
    return a < b
  end)
  for i, pid in ipairs(pids) do
    local package = package_of[pid]
    names[i] = package or known.tags[known.tag_of[pid]].tag
    shown[i] = package or ("tag: " .. names[i])
  end
  known.processes = { pids = pids, names = names, shown = shown }
  return known.processes
end

-- Which processes match, as positions in the list of all, and whether they are
-- a guess. Digits find the PIDs that have them; other text finds names, the best
-- first.
local function find_processes(processes, text)
  local found = {}
  if text == "" then
    for i in ipairs(processes.pids) do found[i] = i end
    return found, false
  end
  if text:find("^%d+$") then
    for i, pid in ipairs(processes.pids) do
      if tostring(pid):find(text, 1, true) then found[#found + 1] = i end
    end
    return found, false
  end
  local names = processes.names
  if #names > MOST_NAMES then names = table.move(names, 1, MOST_NAMES, 1, {}) end
  local hits = fuzzy.match(text, names, MOST_HITS)
  -- A name with a typing mistake shows only if no name has the whole text.
  local is_guess = true
  for _, hit in ipairs(hits) do
    if hit.distance == 0 then is_guess = false end
  end
  for _, hit in ipairs(hits) do
    if is_guess or hit.distance == 0 then found[#found + 1] = hit.index end
  end
  return found, is_guess and #found > 0
end

local function fill_once()
  local source = SOURCES.pid
  local known = source.known
  if not known then
    list:clear()
    state:setText(source.failure or "Reading the log…")
    return
  end
  local processes = processes_of(known)
  local found, is_guess = find_processes(processes, search)
  list:clear()
  if #found == 0 then
    state:setText("No process matches")
    return
  end
  local note = "Double-click a process to add its PID to the quick filter."
  if is_guess then note = "No exact match. Did you mean one of these? " .. note end
  if #found > PROCESSES then
    note = ("%s The list shows %d of %s."):format(note, PROCESSES, grouped(#found))
  end
  state:setText(note)
  list:add(ui.ListRow{ prefix = ("%5s"):format("PID"), text = "Package, or top tag",
                       detail = "Lines", enabled = false })
  for i = 1, math.min(#found, PROCESSES) do
    local at = found[i]
    local pid = processes.pids[at]
    list:add(ui.ListRow{ prefix = ("%5d"):format(pid), text = processes.shown[at],
                         detail = grouped(known.lines_of[pid]),
                         onDoublePressed = function() add_to_filter(pid) end })
  end
end

-- Fills the panel. A task can stop at any place and let another one run, so one
-- task fills, and fills again if something changed in between.
local wanted, filled, is_filling = 0, 0, false
local function fill_panel()
  if not list then return end
  wanted = wanted + 1
  while not is_filling and filled ~= wanted do
    is_filling = true
    local now = wanted
    fill_once()
    filled = now
    is_filling = false
  end
end

local function search_for(text)
  text = text:match("^%s*(.-)%s*$")
  if text == search then return end
  search = text
  fill_panel()
end

after_read = function(source)
  if latest and SOURCES[latest.name] == source then show(latest) end
  if source == SOURCES.pid then fill_panel() end
end

plugin.registerLogcatPanel{
  build = function(panel)
    state = ui.Text{ size = "small" }
    list = ui.Column{ gap = 0 }
    panel:add(ui.Row{ ui.TextField{ placeholder = "Search PID, package or tag",
                                    grow = true, onEdit = search_for,
                                    onChanged = search_for } })
    panel:add(state)
    panel:add(list)
    fill_panel()
  end,
  onOpen = function(panel)
    local source = SOURCES.pid
    refresh(source, true)
    -- Then a log that opens later, or that grows. Each read is of the whole
    -- log, so a read that takes long is rare.
    while true do
      task.sleep(LOOK)
      if not panel:isShown() then return end
      if not source.known
        or task.now() - source.read_at >= math.max(PAUSE, SHARE * source.took) then
        refresh(source)
      end
    end
  end,
}
