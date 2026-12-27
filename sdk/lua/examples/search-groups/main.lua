-- Gives each group of the active search a color: in the rows of the search
-- results, and in the copy of the query in their header.

local COLORS = { "cyan", "orange", "magenta", "green", "yellow" }

local function colorOf(i)
  return COLORS[(i - 1) % #COLORS + 1]
end

plugin.registerLogcatPainter(function(line, view)
  if view.panel ~= "search" or not view.search then
    return
  end
  local paints = {}
  for _, match in ipairs(view.search:matches(line.text)) do
    for i, group in ipairs(match.groups) do
      -- A group with no part in the match is false. A painter may give 64
      -- paints for a row.
      if group and #paints < 64 then
        paints[#paints + 1] = { from = group.from, to = group.to,
                                color = colorOf(i), style = "highlight" }
      end
    end
  end
  return paints
end)

plugin.registerLogcatQueryPainter(function(search)
  local paints = {}
  for i, group in ipairs(search.groups) do
    if i <= 64 then
      paints[i] = { from = group.from, to = group.to,
                    color = colorOf(i), style = "highlight" }
    end
  end
  return paints
end)
