-- Suggests the tags of the log in the Tag field, and lists the tags with the
-- most lines in the Plugins tab of the Logcat page.

local MOST_ROWS = 10

-- The last answer of the scan, and its names in the same order.
local tags, names
local reading = false

-- Reads the log if it changed. One scan at a time: a scan reads the whole log.
local function refresh()
  if reading or (tags and logcat.isCurrent(tags)) then return end
  reading = true
  local new, reason, message = logcat.countLinesByTagAndPid()
  reading = false
  if not new then
    print("no counts: " .. (message or reason or ""))
    return
  end
  tags, names = new, {}
  for i = 1, math.min(#new, 20000) do names[i] = new[i].tag end
end

local function show(field)
  if not tags or field.word.text == "" then
    return field:showSuggestions({})
  end
  local rows = {}
  local hits = fuzzy.match(field.word.text, names, MOST_ROWS)
  for i, hit in ipairs(hits) do
    local tag = tags[hit.index]
    rows[i] = {
      text = tag.tag, detail = tag.lines .. " lines",
      marks = hit.marks, guess = hit.distance > 0,
      onPicked = function(now)
        now:replace(now.word.from, now.word.to, tag.tag)
      end,
    }
  end
  return field:showSuggestions({ { heading = "Tags", rows = rows } })
end

plugin.registerLogcatFieldListener{
  fields = { "tag" },
  onEdit = function(field)
    show(field)              -- with the names that are known now
    task.spawn(function()    -- the next edit ends this task, but not that one
      refresh()
      show(field)            -- does nothing if the user typed more
    end)
  end,
}

local list

plugin.registerLogcatPanel{
  build = function(panel)
    list = ui.Column{ gap = 0 }
    panel:add(list)
  end,
  onOpen = function()
    refresh()
    list:clear()
    for i = 1, math.min(tags and #tags or 0, MOST_ROWS) do
      local tag = tags[i]
      list:add(ui.ListRow{
        text = tag.tag, detail = tostring(tag.lines),
        onPressed = function() logcat.setQuickFilter{ tag = tag.tag } end,
      })
    end
  end,
}
