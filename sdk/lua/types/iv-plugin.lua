---@meta
-- The plugin API of the app, for lua-language-server. It describes; it never
-- runs. The design in the app's repository is
-- docs/features/plugin-platform/DESIGN.md, section 2. The names of
-- keys and icons are in iv-names.lua, which scripts/generate_plugin_types.py
-- makes. A call that waits works only in a task: outside one, it is an error.

-- Actions -------------------------------------------------------------------

---@alias IvKeyAction "down"|"up"|"press"
---@alias IvTouchAction "down"|"move"|"up"
---@alias IvDirection "up"|"up-right"|"right"|"down-right"|"down"|"down-left"|"left"|"up-left"

-- Components ----------------------------------------------------------------

---A component, made by one of the `ui` constructors. A card takes
---IconButton, RotaryControl, GridLayout, Custom and Slider; a page takes the
---others and Slider, for now.
---@class IvComponent
local IvComponent = {}

---@param on boolean Grey and with no input when false
function IvComponent:setEnabled(on) end
---@return boolean
function IvComponent:isEnabled() end
---@param on boolean Takes no room when false
function IvComponent:setVisible(on) end
---@return boolean
function IvComponent:isVisible() end
---@param text string? nil: none
function IvComponent:setTooltip(text) end
---The container, or nil: in a page, in a card, or in no place.
---@return IvComponent?
function IvComponent:parent() end

---The fields of all components of a page.
---@class IvCommonSpec
---@field enabled? boolean true if not given
---@field visible? boolean true if not given
---@field tooltip? string
---@field width? number The width of a control, or of a cell in a Row
---@field grow? boolean In a Row: takes the free width

---@class IvTextSpec: IvCommonSpec
---@field text? string
---@field size? "normal"|"small"|"title"
---@field mono? boolean
---@field color? IvColor

---@class IvButtonSpec: IvCommonSpec
---@field text? string A text or an icon, or both
---@field icon? IvIconName
---@field kind? "normal"|"main"
---@field onPressed? fun() When the button goes down
---@field onReleased? fun() When it goes up

---@class IvToggleButtonSpec: IvCommonSpec
---@field text? string
---@field icon? IvIconName
---@field value? boolean
---@field onChanged? fun(on: boolean)

---@class IvOnOffSpec: IvCommonSpec
---@field text? string
---@field value? boolean
---@field onChanged? fun(on: boolean)

---@class IvTextFieldSpec: IvCommonSpec
---@field value? string
---@field placeholder? string
---@field mono? boolean
---@field onChanged? fun(text: string) When the user presses Enter or leaves the field
---@field onEdit? fun(text: string) At each edit

---@class IvChoiceSpec: IvCommonSpec
---@field choices (string|IvOptionChoice)[] From 1 to 1000, each value once
---@field value? string One of the values. The first if not given
---@field onChanged? fun(value: string)

---@class IvListRowSpec: IvCommonSpec
---@field prefix? string Before the text, in the font of the log. Pad it with spaces to line up the rows
---@field text? string
---@field detail? string At the right
---@field icon? IvIconName
---@field mono? boolean
---@field selected? boolean
---@field onPressed? fun()
---@field onDoublePressed? fun() A row with onPressed too runs that for each of the two clicks
---The array part: components at the right of the row.

---@class IvProgressSpec: IvCommonSpec
---@field value? number From 0 to 1. nil: busy

---@class IvSpacerSpec: IvCommonSpec
---@field size? number 8 if not given

---@class IvColumnSpec: IvCommonSpec
---@field gap? number 8 if not given
---The array part: the children.

---@class IvRowSpec: IvCommonSpec
---@field gap? number 8 if not given
---@field align? "start"|"center"|"end" Up and down. "center" if not given
---The array part: the children.

---@class IvSectionSpec: IvCommonSpec
---@field title? string
---@field icon? IvIconName
---The array part: the children.

---@class IvTab
---@field title string
---@field content IvComponent

---@class IvTabsSpec: IvCommonSpec
---@field value? integer The tab shown, from 1
---@field onChanged? fun(tab: integer)
---The array part: IvTab tables.

---A component with a value: Checkbox, Switch, ToggleButton, TextField,
---Dropdown, SegmentedControl, Progress, Tabs and Slider. `setValue` gives back
---the value that it kept, and never calls `onChanged`.
---@class IvValue: IvComponent
local IvValue = {}
---@return boolean|integer|number|string|nil
function IvValue:getValue() end
---@param value boolean|integer|number|string|nil
---@return boolean|integer|number|string|nil
function IvValue:setValue(value) end
---Dropdown and SegmentedControl. A value that is no longer a choice becomes
---the first.
---@param choices (string|IvOptionChoice)[]
function IvValue:setChoices(choices) end

---Text, Button, ToggleButton, Checkbox, Switch, ListRow and IconButton.
---@class IvTexted: IvComponent
local IvTexted = {}
---@param text string
function IvTexted:setText(text) end
---@return string
function IvTexted:getText() end
---ListRow only.
---@param text string
function IvTexted:setDetail(text) end
---ListRow only.
---@param on boolean
function IvTexted:setSelected(on) end

---Column, Row, Section, Tabs and ListRow. A component is in one place at a
---time: remove it before it goes to another.
---@class IvContainer: IvComponent
local IvContainer = {}
---@param component IvComponent|IvTab An IvTab for Tabs
function IvContainer:add(component) end
---@param index integer From 1
---@param component IvComponent|IvTab
function IvContainer:insert(index, component) end
---@param component IvComponent
function IvContainer:remove(component) end
function IvContainer:clear() end
---@return IvComponent[]
function IvContainer:children() end
---Section only.
---@param title string
function IvContainer:setTitle(title) end

---@class IvIconButtonSpec
---@field icon IvIconName Lucide's name
---@field text string Short. Shown in capitals under the icon
---@field onPressed? fun() Runs when the user presses the button
---@field onReleased? fun() Runs when the user lets the button go

---The two functions of a part of a knob. Give one of them at least.
---@class IvPressedForm
---@field onPressed? fun() Runs on press
---@field onReleased? fun() Runs on release

---The two functions of a nudge. They get the direction.
---@class IvNudgePressedForm
---@field onPressed? fun(direction: IvDirection)
---@field onReleased? fun(direction: IvDirection)

---The two halves of the ring. A press is one step.
---@class IvRotateForm
---@field cw? IvPressedForm Clockwise
---@field ccw? IvPressedForm Counter-clockwise

---One action for each direction.
---@class IvNudgeForm
---@field up? IvPressedForm
---@field ["up-right"]? IvPressedForm
---@field right? IvPressedForm
---@field ["down-right"]? IvPressedForm
---@field down? IvPressedForm
---@field ["down-left"]? IvPressedForm
---@field left? IvPressedForm
---@field ["up-left"]? IvPressedForm

---@class IvRotaryControlSpec
---@field nudges? 4|8 8 if not given
---@field size? number The diameter. 160 if not given
---@field center? IvPressedForm
---@field rotate? IvRotateForm
---@field nudge? IvNudgeForm|IvNudgePressedForm

---@class IvGridLayoutSpec
---@field rows integer
---@field cols integer
---@field title? string Shown over the grid, in small capitals

---@class IvGridLayout: IvComponent
local IvGridLayout = {}

---Puts a component in a cell. Rows and columns count from 1.
---@param row integer
---@param col integer
---@param component IvComponent
function IvGridLayout:at(row, col, component) end

---@class IvSliderSpec
---@field min number The least value. Less than `max`
---@field max number The greatest value
---@field step number More than 0, and at most `max - min`. The buttons move the value by it, and the drag stops at each step
---@field value? number The first value. Made to fit like `setValue`. `min` if not given
---@field onChanged? fun(value: number) Called when the user changes the value, with the new value. Not called by `setValue`

---A bar with a thumb to drag, and a button at each end that moves it one step.
---The value is an integer when `min`, `max` and `step` are whole numbers, and a
---float if not.
---@class IvSlider: IvComponent
local IvSlider = {}

---Sets the value. It is kept from `min` to `max`, and moved to the nearest step
---(`max` is a value, too). Does not call `onChanged`.
---@param value number
---@return number value The value that was kept
function IvSlider:setValue(value) end

---The value now: the user's last change, or the last `setValue`.
---@return number
function IvSlider:getValue() end

---@class IvCustomSpec
---@field width number
---@field height number
---@field draw fun(ui: IvUi) Called each frame
---@field release_all? fun() Called when the app releases what is held

-- ui ------------------------------------------------------------------------

---@alias IvColor "table"|"panel"|"bar"|"raised"|"line"|"strong"|"hover"|"text"|"dim"|"faint"|"selected"|"focus"|"accent"|"on-accent"|"hit"|"hit-text"|"red"|"orange"|"yellow"|"olive"|"green"|"teal"|"blue"|"violet"|"pink"|"brown"

---@class IvStyle
---@field fill? IvColor
---@field stroke? IvColor
---@field width? number The width of a line
---@field radius? number Rounds the corners of `ui.rect`
---@field size? "small"|"normal"|"title" For `ui.text`

---@class IvHit
---@field pressed boolean The button went down on the area this frame
---@field held boolean The button is down, since a press on the area
---@field released boolean The button went up this frame, after a press on the area
---@field hovered boolean The mouse is over the area

---The components, and the drawing calls of a `Custom` area.
---@class IvUi
ui = {}

---@param spec IvIconButtonSpec
---@return IvComponent
function ui.IconButton(spec) end

---@param spec IvRotaryControlSpec
---@return IvComponent
function ui.RotaryControl(spec) end

---@param spec IvGridLayoutSpec
---@return IvGridLayout
function ui.GridLayout(spec) end

---@param spec IvCustomSpec
---@return IvComponent
function ui.Custom(spec) end

---@param spec IvSliderSpec
---@return IvSlider
function ui.Slider(spec) end

---@param spec IvTextSpec
---@return IvTexted
function ui.Text(spec) end
---@param spec IvButtonSpec
---@return IvTexted
function ui.Button(spec) end
---@param spec IvToggleButtonSpec
---@return IvValue
function ui.ToggleButton(spec) end
---@param spec IvOnOffSpec
---@return IvValue
function ui.Checkbox(spec) end
---@param spec IvOnOffSpec
---@return IvValue
function ui.Switch(spec) end
---@param spec IvTextFieldSpec
---@return IvValue
function ui.TextField(spec) end
---@param spec IvChoiceSpec
---@return IvValue
function ui.Dropdown(spec) end
---@param spec IvChoiceSpec
---@return IvValue
function ui.SegmentedControl(spec) end
---@param spec IvListRowSpec
---@return IvContainer
function ui.ListRow(spec) end
---@param spec IvProgressSpec
---@return IvValue
function ui.Progress(spec) end
---@param spec? IvCommonSpec
---@return IvComponent
function ui.Divider(spec) end
---@param spec? IvSpacerSpec
---@return IvComponent
function ui.Spacer(spec) end
---@param spec IvColumnSpec
---@return IvContainer
function ui.Column(spec) end
---@param spec IvRowSpec
---@return IvContainer
function ui.Row(spec) end
---@param spec IvSectionSpec
---@return IvContainer
function ui.Section(spec) end
---@param spec IvTabsSpec
---@return IvValue|IvContainer
function ui.Tabs(spec) end

-- The calls below work only in the `draw` function of a `Custom` area. Points
-- are from the area's top left corner.

---@param x1 number
---@param y1 number
---@param x2 number
---@param y2 number
---@param style? IvStyle
function ui.line(x1, y1, x2, y2, style) end

---@param x number
---@param y number
---@param w number
---@param h number
---@param style? IvStyle
function ui.rect(x, y, w, h, style) end

---@param x number The center
---@param y number The center
---@param r number
---@param style? IvStyle
function ui.circle(x, y, r, style) end

---An arc. Angles in radians, 0 at the right, clockwise.
---@param x number The center
---@param y number The center
---@param r number
---@param from number
---@param to number
---@param style? IvStyle
function ui.arc(x, y, r, from, to, style) end

---@param x number
---@param y number
---@param s string
---@param style? IvStyle
function ui.text(x, y, s, style) end

---@param x number
---@param y number
---@param name IvIconName
---@param style? IvStyle
function ui.icon(x, y, name, style) end

---An area that takes the mouse, for this frame.
---@param id string|number Unique in the `Custom` area
---@param x number
---@param y number
---@param w number
---@param h number
---@return IvHit
function ui.hit(id, x, y, w, h) end

---The mouse position in the area, and the wheel steps of this frame.
---@return number x
---@return number y
---@return number wheel
function ui.mouse() end

-- plugin and system --------------------------------------------------------

---The card of a plugin on one mirror's panel: a column of components.
---@class IvCard
local IvCard = {}

---Adds a component at the end.
---@param component IvComponent
function IvCard:add(component) end

---Puts a component at `index`, from 1.
---@param index integer
---@param component IvComponent
function IvCard:insert(index, component) end

---Takes a component out. It must be in the card.
---@param component IvComponent
function IvCard:remove(component) end

---Takes all components out.
function IvCard:clear() end

---A rail page of a plugin: a column of components, with its title over it.
---@class IvPage
---@field id string The id of registerRailPage
local IvPage = {}
---@param component IvComponent
function IvPage:add(component) end
---@param index integer From 1
---@param component IvComponent
function IvPage:insert(index, component) end
---@param component IvComponent
function IvPage:remove(component) end
function IvPage:clear() end
---@return IvComponent[]
function IvPage:children() end
---@return boolean shown The user sees the page now
function IvPage:isShown() end

---@class IvRailPageSpec
---@field id string Letters, digits, "-" and "_". Unique in the plugin
---@field title string On the rail and at the top of the page
---@field icon IvIconName
---@field build fun(page: IvPage) A task, at the first show
---@field onShow? fun(page: IvPage) A task, at each show
---@field onHide? fun(page: IvPage) A task, at each hide

---@class IvMirrorPluginCardSpec
---@field build fun(card: IvCard, scrcpyChannel: IvScrcpyChannel) A task, each time that the mirror starts. The card's tasks end when the mirror stops

---The plugin: its name, its title, and the register calls.
---@class IvPlugin
---@field name string The name of plugin.toml
---@field title string The title of plugin.toml, or the name
---@field args table<string, string> What the site gave to the plugin on the web, with `window.ivPluginArgs`. Read-only. Empty on desktop. Check a value as you check text that the user types
plugin = {}

---Gives the plugin a card on each mirror's panel. Only while the plugin loads,
---and once.
---@param spec IvMirrorPluginCardSpec
function plugin.registerMirrorPluginCard(spec) end

---Gives the plugin a page on the rail, after the app's pages. Only while the
---plugin loads; at most 16. Pages that do not fit go into More.
---@param spec IvRailPageSpec
function plugin.registerRailPage(spec) end

---Shows a rail page of the plugin, as a click on the rail does. In a task only.
---Use it only as the answer to something that the user started, such as a press
---or a link to the viewer.
---@param id string The id that registerRailPage got
function plugin.showRailPage(id) end

---@class IvAdbSourceSpec
---@field id string Unique in the plugin; the rules of an option key.
---@field title string The choice of "ADB source" on the Settings page.
---@field connect fun(): IvHelper?, string?, string? A task. Returns a helper of helper.spawnProcess, which the app then owns.

---Desktop only: nil on the web. In the load phase only. A remote source of
---ADB, served by a helper over its input and output. The protocol is in
---docs/features/remote-adb/DESIGN.md.
---@param spec IvAdbSourceSpec
function plugin.registerAdbSource(spec) end

---@class IvMirrorSourceSpec
---@field id string Unique among the mirror sources of the plugin; the rules of an option key.
---@field title string The choice of "Mirror source" on the Settings page.
---@field connect fun(): IvHelper?, string?, string? A task. Returns a helper of helper.spawnProcess, which the app then owns.
---@field adbSource? string The id of an ADB source of this plugin. When the user picks this mirror, the app picks that ADB source too. The user can change it after that. Not given: the ADB source stays

---Desktop only: nil on the web. In the load phase only. A mirror that a
---backend shares between its viewers, served by a helper over its input and
---output. `connect` can return the helper of an ADB source that still runs.
---The protocol is in docs/features/shared-mirror/DESIGN.md.
---@param spec IvMirrorSourceSpec
function plugin.registerMirrorSource(spec) end

-- The logcat painters ----------------------------------------------------------
-- docs/features/logcat-painter/DESIGN.md

---@alias IvUserColor string "red", "orange", "yellow", "green", "cyan", "blue", "purple" or "magenta", alone or with " lightest", " lighter", " darker" or " darkest"

---@class IvPosition
---@field from integer From 1, as string.find
---@field to integer The last byte

---@class IvLogPaint
---@field color IvUserColor
---@field style? "color"|"highlight" "color" if not given
---@field field? "time"|"pid"|"tid"|"level"|"tag"|"message" What from and to count in. The search line if not given
---@field from? integer The start of the field if not given
---@field to? integer The end of the field if not given. With no field, from and to: the whole row

---@class IvLogMatch: IvPosition
---@field groups (IvPosition|false)[] false for a group with no part in the match

---@class IvLogQuery
---@field pattern string The RE2 pattern
---@field ignoreCase boolean
local IvLogQuery = {}
---The first match in s at or after init, or nothing.
---@param s string
---@param init? integer
---@return integer? from
---@return integer? to
function IvLogQuery:find(s, init) end
---The matches in s, at most 32.
---@param s string
---@return IvLogMatch[]
function IvLogQuery:matches(s) end

---@class IvLogSearch: IvLogQuery
---@field text string As typed
---@field regex boolean The Re button
---@field groups IvPosition[] Where each group is in text

---@class IvLogFilterFields
---@field levels? ("V"|"D"|"I"|"W"|"E"|"F"|"S")[]
---@field pid? IvLogQuery
---@field tid? IvLogQuery
---@field tag? IvLogQuery
---@field message? IvLogQuery
---@field line? IvLogQuery

---@class IvLogFilter: IvLogFilterFields
---@field name string
---@field kind "positive"|"negative"|"color"
---@field color? IvUserColor
---@field style "color"|"highlight"

---@class IvLogView
---@field panel "log"|"search"
---@field search? IvLogSearch The search of the results
---@field quick IvLogFilterFields The quick filter that is applied
---@field filters IvLogFilter[] Those that are on, in the user's order

---@class IvLogLine
---@field time? string "MM-DD HH:MM:SS.mmm"
---@field pid? integer
---@field tid? integer
---@field level? "V"|"D"|"I"|"W"|"E"|"F"|"S"
---@field tag string
---@field message string
---@field text string The search line: the fields joined, as a search reads them

---Colors rows of the log and of the search results. Only while the plugin
---loads, and once. The function cannot wait, and runs once for each row that
---comes on screen.
---@param painter fun(line: IvLogLine, view: IvLogView): IvLogPaint[]?
function plugin.registerLogcatPainter(painter) end

---Colors the copy of the query in the header of the search results. Only while
---the plugin loads, and once. Positions are in search.text; no "field".
---@param painter fun(search: IvLogSearch): IvLogPaint[]?
function plugin.registerLogcatQueryPainter(painter) end

---Asks the app to paint the rows again, as a painter's rules changed. In a
---task only. A change of the search, the filters or an option does it already.
function plugin.repaintLogcat() end

-- The Logcat page -------------------------------------------------------------
-- docs/features/logcat-plugins/DESIGN.md

---@alias IvLogFieldName "pid"|"tid"|"tag"|"message"

---The part of the text at the cursor, between "|", "(", ")", "^", "$" or the
---ends of the text. For an empty word, `to` is `from - 1`.
---@class IvLogWord: IvPosition
---@field text string

---A field of the quick filter or of the filter dialog, as it was at one edit
---or at one pick.
---@class IvLogField
---@field name IvLogFieldName
---@field text string
---@field cursor integer From 1 to #text + 1
---@field word IvLogWord
local IvLogField = {}
---Shows rows in place of those that the plugin showed before. An empty list
---with no note removes them. The app shows at most 50 rows for all plugins.
---@param groups IvSuggestionGroup[]
---@param options? { note?: string } note: a line under the rows
---@return boolean shown false if the text is no longer field.text
function IvLogField:showSuggestions(groups, options) end
---The pause in typing does not apply this text. Only in onEdit, before its
---first wait. The next edit ends the hold. Enter, a pick and leaving the field
---still apply the text.
function IvLogField:holdApply() end
---Puts text in place of the bytes from..to, and the cursor after it. To add
---text and replace none, to is from - 1. Only in onPicked.
---@param from integer
---@param to integer
---@param text string
---@return boolean replaced false if the text changed since the pick
function IvLogField:replace(from, to, text) end

---@class IvSuggestion
---@field text string
---@field detail? string At the right
---@field marks? integer[] The positions in text to mark, from 1, such as those of a match
---@field guess? boolean Shows the chip "Did you mean"
---@field indent? boolean Moves the row to the right
---@field onPicked? fun(field: IvLogField) A task. Gets the field as it is at the pick

---@class IvSuggestionGroup
---@field heading? string
---@field rows IvSuggestion[]

---@class IvLogFieldListenerSpec
---@field fields IvLogFieldName[] The fields to hear of
---@field onEdit fun(field: IvLogField) A task, when a field gets the keyboard, and at each change of its text or its cursor. The next one ends it

---Hears of what the user types in the fields of the log. Only while the plugin
---loads, and once.
---@param spec IvLogFieldListenerSpec
function plugin.registerLogcatFieldListener(spec) end

---The section of the plugin in the Plugins tab of the Logcat page.
---@class IvLogcatPanel
local IvLogcatPanel = {}
---@param component IvComponent
function IvLogcatPanel:add(component) end
---@param index integer From 1
---@param component IvComponent
function IvLogcatPanel:insert(index, component) end
---@param component IvComponent
function IvLogcatPanel:remove(component) end
function IvLogcatPanel:clear() end
---@return IvComponent[]
function IvLogcatPanel:children() end
---@return boolean open Whether the section is open, in a tab that shows
function IvLogcatPanel:isShown() end

---@class IvLogcatPanelSpec
---@field build fun(panel: IvLogcatPanel) A task, when the section opens for the first time
---@field onOpen? fun(panel: IvLogcatPanel) A task, each time that it opens, and when the tab shows again

---Gives the plugin a section in the Plugins tab, with the title of the plugin.
---Only while the plugin loads, and once.
---@param spec IvLogcatPanelSpec
function plugin.registerLogcatPanel(spec) end

---The log of the window. All its calls work in a task only.
logcat = {}

---"no log": no line is loaded. "closed": the log closed during the scan.
---"busy": 4 scans of the plugin wait. "failed": see the message.
---@alias IvScanReason "no log"|"closed"|"busy"|"failed"

---@class IvTagCount
---@field tag string
---@field lines integer
---@field ids integer[] The PIDs, or the TIDs, that wrote the tag: the one with the most lines first
---@field idLines integer[] The lines of each of ids

---The tag with the most lines is first.
---@class IvTagCounts
---@field [integer] IvTagCount
---@field cut boolean The pairs with the fewest lines are missing: there are more than 50,000

---@class IvFoundLines
---@field [integer] IvLogLine
---@field cut boolean More lines match than the limit

---Counts the lines of each tag and PID, in all the loaded lines, also those
---that the filters hide. It waits, and reads the whole log.
---@return IvTagCounts|nil counts
---@return IvScanReason|nil reason
---@return string|nil message
function logcat.countLinesByTagAndPid() end

---The same with TIDs.
---@return IvTagCounts|nil counts
---@return IvScanReason|nil reason
---@return string|nil message
function logcat.countLinesByTagAndTid() end

---An RE2 pattern, or a table with one. It matches a part of the field.
---@alias IvLogPattern string|{ [1]: string, ignoreCase?: boolean }

---A line must match all that is given.
---@class IvFindSpec
---@field limit integer From 1 to 10,000
---@field pid? IvLogPattern
---@field tid? IvLogPattern
---@field tag? IvLogPattern
---@field message? IvLogPattern
---@field levels? ("V"|"D"|"I"|"W"|"E"|"F"|"S")[]

---The first lines that match, in the order of the log. It waits.
---@param spec IvFindSpec
---@return IvFoundLines|nil lines
---@return IvScanReason|nil reason
---@return string|nil message
function logcat.findLines(spec) end

---Whether the log is the same as when this answer was made: no new line, and
---no other log.
---@param answer IvTagCounts|IvFoundLines
---@return boolean
function logcat.isCurrent(answer) end

---@class IvQuickFilter
---@field pid? string
---@field tid? string
---@field tag? string
---@field message? string

---The texts of the quick filter, as typed.
---@return IvQuickFilter
function logcat.quickFilter() end

---Sets the fields that are given, and applies them at once. "" clears a field.
---@param texts IvQuickFilter
function logcat.setQuickFilter(texts) end

fuzzy = {}

---@class IvFuzzyHit
---@field index integer In names
---@field distance integer The characters of the word that are missing: 0 to 2
---@field spread integer The length of the part that matches
---@field marks integer[] The positions that match, from 1

---The names that have the characters of the word in the same order, the best
---first. Equal hits keep the order of names. In a task only.
---@param word string An empty one gives no hits
---@param names string[] At most 20,000
---@param limit integer At most 1,000
---@return IvFuzzyHit[]
function fuzzy.match(word, names, limit) end

---@alias IvOptionValue boolean|integer|number|string

---A choice of a "choice" option: the value that is kept, and what the
---drop-down shows. A plain string is a value and its label.
---@class IvOptionChoice
---@field value string
---@field label? string The value, if none

---@class IvOptionSpec
---@field key string Letters, digits, "-" and "_"; not "version". Unique in the plugin
---@field type "boolean"|"integer"|"number"|"string"|"choice"
---@field default IvOptionValue Of the type, in the range, one of the choices
---@field title string The name that the settings page shows
---@field description? string Under the title
---@field min? number "integer" and "number" only
---@field max? number "integer" and "number" only
---@field choices? (string|IvOptionChoice)[] "choice" only, in the drop-down's order
---@field secret? boolean A configuration file does not hold the value

---Gives the plugin an option on the settings page, in the order of the calls.
---Only while the plugin loads. At most 200. A spec that breaks a rule is an
---error with its line.
---@param spec IvOptionSpec
function plugin.registerOption(spec) end

---The options of the plugin. The app keeps them between runs.
---@class IvOptions
options = {}

---The value of an option, or its default. Not while the plugin loads.
---@param key string A key that the plugin registered
---@return IvOptionValue
function options.get(key) end

---Keeps a value and shows it on the settings page. It does not call the
---function of `onChanged`. Not while the plugin loads. A value at the default
---is not kept: the default shows again after it.
---@param key string A key that the plugin registered
---@param value IvOptionValue
---@return true|nil ok
---@return "invalid"|"not kept"|nil reason
---@return string|nil message Such as "Must be from 1 to 40"
function options.set(key, value) end

---Runs a function as a task for each change on the settings page, and for
---Reset, with the default. One for each plugin: a second call replaces it;
---nil stops it. Not in a draw function.
---@param handler fun(key: string, value: IvOptionValue)|nil
function options.onChanged(handler) end

-- The configuration of the app ------------------------------------------------
-- README.md, section "Change the configuration".

---Runs the function as a task, one time, when the app starts with the plugin.
---It runs again after **Reload**, and when the user turns the plugin on. Call
---it one time only, while the plugin loads or in a task. Not in a draw
---function.
---@param handler fun()
function plugin.onStart(handler) end

---Files that the user picks.
dialog = {}

---Waits. The user picks a file, and the plugin gets its content and its name.
---On the web, the browser shows the chooser only immediately after a click.
---Without a click, the reason is "cancelled". In a task only.
---@return string? content
---@return string name The name of the file, or the reason: "busy" while another file chooser is open, "cancelled", "too large" (more than 1 MB)
function dialog.pickFile() end

---Waits. Asks the user where to write a file, and gives the full path. A helper
---then writes the file. Desktop only: on the web, use `tempFiles.saveAs` or
---`system.openUrl`. In a task only.
---@param name string The name that the dialog starts with. Not a path
---@return string? path
---@return string? reason "cancelled", "busy" while another save dialog is open, "bad name", or "no dialog" on the web
function dialog.chooseSaveFile(name) end

-- Log sources -----------------------------------------------------------------
-- docs/features/log-source/DESIGN.md, section 2.2

---A log that the plugin adds to the viewer.
---@class IvLogSource
local LogSource = {}

---The state of one save, which the plugin reports in `onSave`. It does not save:
---it only tells the app what to show in the status bar. After `done`, `fail` or
---`cancel`, more reports change nothing.
---@class IvSaveStatus
local SaveStatus = {}

---The save goes on.
---@param share? number From 0 to 1. Not given: the app shows no share
function SaveStatus:progress(share) end

---The save is complete.
---@param name? string The name of the file. Not given: the app shows "Saved"
function SaveStatus:done(name) end

---The save failed.
---@param reason string The user sees it
function SaveStatus:fail(reason) end

---The user gave up. The app shows no message.
function SaveStatus:cancel() end

---@class IvLogSourceSpec
---@field title string The name that the user sees
---@field files string[] In time order, oldest first. Without `engine`: paths from `tempFiles.create`, and on desktop also any full path. With `engine`: names that the server knows
---@field engine? IvHelper The helper that carries the messages of a remote engine. The app owns it from this call on, and `<close>` does not end it. Not given: the engine of the app reads the files
---@field onClosed? fun(reason: "replaced"|"lost"|"removed") "replaced": another log shows, or the user closed this one; `source:open()` shows it again. "lost": the engine is gone, and the source with it. "removed": the user removed the source in the Files tab, and the app deletes its temporary files
---@field onSave? fun(saveStatus: IvSaveStatus, files: string[]) The user pressed Save. `files`: the ones to save, as `files` of the source has them: those of the log on screen, or those ticked in the Files tab, where the log does not have to show. A task: it can wait. Its end with no report is `done`, and an error in it is `fail`. One save runs at a time. Not given: Save is off for this source

---Adds a log to the viewer. It does not show yet. The source stays until
---`source:remove()`, also when no variable holds it. When the plugin reloads or
---stops, its sources are removed. In a task only.
---@param spec IvLogSourceSpec
---@return IvLogSource? source
---@return string? reason "a file is not a temporary file of this plugin", "not a full path: ...", or "no log"
function logcat.addSource(spec) end

---Shows the log in place of what shows, with no question to the user, on a page
---that has the log. Does not wait for the log to load. In a task only.
---@return true? ok
---@return string? reason "lost" or "removed"
function LogSource:open() end

---Removes the source. Its log closes if it shows, and the helper of `engine`
---ends. In a task only.
function LogSource:remove() end

-- Temporary files -----------------------------------------------------------
-- docs/features/log-source/DESIGN.md, section 2.1

---Files that a helper of the plugin writes, such as a log that it downloads.
---The app removes them 3 days after they were made.
tempFiles = {}

---Waits. Makes a new place for a file, with a folder of its own. The file is
---not there yet: give the path to a helper, which writes it. On the web, the
---path is from the root of OPFS, and a Worker opens it with
---`navigator.storage.getDirectory()`. In a task only.
---@param name string The name that the user sees. No folder, no character that Windows refuses, at most 200 bytes
---@return string? path
---@return string? reason "bad name", or why the folder is not there
function tempFiles.create(name) end

---Waits. The files of this plugin that are there, oldest first. It also gives
---the files of earlier runs, and files that a helper still writes. So keep a note
---of each complete file in `storage`. In a task only.
---@return string[]? paths
---@return string? reason
function tempFiles.list() end

---Waits. Removes a file of this plugin, with its folder. A file that is gone
---already is no error. In a task only.
---@param path string A path from `tempFiles.create`
---@return true? ok
---@return string? reason "in use", "not a temporary file of this plugin", or another
function tempFiles.remove(path) end

---Waits. Saves files of this plugin as one file, joined in the order of the
---list. On desktop, the user picks the place. On the web, the browser downloads
---the file, and continues after this call: do not remove the files immediately.
---In a task only.
---@param paths string[] Paths from `tempFiles.create`
---@param name string The name that the save starts with
---@return string? name The name of the saved file
---@return string? reason "cancelled", "busy" while another save is open, "bad name", "not a temporary file of this plugin", or another
function tempFiles.saveAs(paths, name) end

---The configuration of the app, as the text of a configuration file.
config = {}

---The text of all the configuration, as an export gives it. A setting that
---waits for a restart has its new value. Secret options are not in it. In a
---task only.
---@return string? text
---@return "no configuration"? reason
function config.get() end

---@class IvApplyOptions
---@field replaceAll? boolean Also removes the filter sets and the quick command groups that are not in the text

---Waits. Writes the text of a configuration file into the configuration. A set
---or a group of the text replaces the one with the same name. An error changes
---nothing. Settings apply at the next start of the app. In a task only.
---@param text string The line `format = 1` is necessary
---@param options? IvApplyOptions
---@return true? ok
---@return string[]|string skipped The parts that the app did not read, or the error
function config.apply(text, options) end

---Runs a function as a task when the configuration changes, about 1 second
---after the last change. It does not run for a change that this plugin made.
---One for each plugin: a second call replaces it; nil stops it. Call it while
---the plugin loads or in a task. Not in a draw function.
---@param handler fun()|nil
function config.onChanged(handler) end

---Values that the plugin keeps between runs. They are not on the settings
---page, and a configuration file does not hold them. A plugin reads only its
---own values.
storage = {}

---Keeps a value. nil removes the key. In a task only.
---@param key string Letters, digits, "-" and "_"; not "version"
---@param value boolean|integer|number|string|nil
---@return true? ok
---@return string? reason Such as that the values of the plugin are more than 256 KB
function storage.set(key, value) end

---In a task only.
---@param key string
---@return boolean|integer|number|string|nil value
function storage.get(key) end

---Facts about the app.
---@class IvSystem
---@field platform "macos"|"windows"|"linux"|"web"
system = {}

---Opens the URL in the browser of the system, or in a new tab on the web. It
---does not wait for the page or the download. Use it for a file on a server, so
---a download tool of the user can take it, and for a sign-in page. A browser can
---refuse a new tab that comes long after the click of the user. In a task only.
---@param url string A full `https` or `http` URL
---@return true? ok
---@return string? reason "bad url", "blocked", or the message of the system
function system.openUrl(url) end

---Loads a Lua file of the plugin once, and gives what it returned. Dots are
---folders: "gen.schema" is the file gen/schema.lua. The file must be in `files`
---of plugin.toml. "flatbuffers" and its parts, such as "flatbuffers.builder",
---come from the app: the FlatBuffers runtime for Lua.
---@param name string
---@return any
function require(name) end

-- The device channels --------------------------------------------------------

---Keys, touches and text through the control socket of one mirror. The global
---is the first mirror's; a card gets its own mirror's. A call while the
---mirror does not run is dropped.
---@class IvScrcpyChannel
scrcpyChannel = {}

---`true` while the mirror runs.
---@return boolean
function scrcpyChannel.ready() end

---Sends a key.
---@param code IvKeyName|integer Android's name with no `KEYCODE_`, or the number
---@param action? IvKeyAction "press" (down, then up) if not given
function scrcpyChannel.key(code, action) end

---Puts a finger on the screen. Out of the display: moved to the edge.
---@param action IvTouchAction
---@param x number Display pixels, as the `size()` of an overlay gives them
---@param y number Display pixels
---@param finger? integer From 0 to 9. 0 if not given
function scrcpyChannel.touch(action, x, y, finger) end

---Types UTF-8 text on the device. Longer than 300 bytes: sent in pieces.
---@param s string
function scrcpyChannel.text(s) end

---The device that the device bar chose, over ADB. No mirror needs to run.
---When the user picks another device, the streams of the old one end with
---"no device".
---@class IvAdbDeviceChannel
adbDeviceChannel = {}

---`true` while a device is chosen.
---@return boolean
function adbDeviceChannel.ready() end

---Runs a shell command, after the commands before it. Its output goes to the
---app's log. It has a limit of 30 s.
---@param command string
function adbDeviceChannel.shell(command) end

---@class IvExecOptions
---@field timeout? integer From 1 to 10000 ms. 500 if not given

---Waits. Runs a shell command, as `shell` does, and gives what it wrote (cut
---at 64 KB). The time counts from when the command starts.
---@param command string
---@param options? IvExecOptions
---@return string? output
---@return "busy"|"timeout"|"no device"|"failed"? reason "busy" while 16 commands wait
function adbDeviceChannel.exec(command, options) end

-- Tasks, streams, assets and the overlay ----------------------------------

---A function that runs apart, in turns with the other tasks.
---@class IvTask
local IvTask = {}

---Waits for the task to end.
---@return any ... What its function returned, or nil and "cancelled"
function IvTask:await() end

---Ends the task. Its `<close>` variables run.
function IvTask:cancel() end

---@return boolean done
function IvTask:done() end

---Tasks. A task that a card's `build` or handler starts belongs to the
---card, as do the tasks that it starts.
task = {}

---Starts `f(...)` as a task, at the next frame.
---@param f function
---@return IvTask? task nil, "busy" with 64 tasks
---@return "busy"? reason
function task.spawn(f, ...) end

---Waits. 0 waits for the next frame.
---@param ms number
function task.sleep(ms) end

---Milliseconds from a fixed point. It only goes up.
---@return integer
function task.now() end

---Waits. Runs a command with no time limit, on a connection of its own.
---@param command string
---@return IvProcess? process
---@return "busy"|"no device"|"failed"? reason
---@return string? message The device's message, with "failed"
function adbDeviceChannel.spawn(command) end

---Waits. A socket of the device: "tcp:<1-65535>" or
---"localabstract:<name>". Another form is an error.
---@param address string
---@return IvSocket? socket
---@return "busy"|"no device"|"failed"? reason
---@return string? message The device's message, such as "connection refused"
function adbDeviceChannel.openTunnel(address) end

---@class IvPushOptions
---@field mode? string Octal, 3 or 4 digits. "644" if not given

---Waits. Copies a declared asset to `path` on the device.
---@param asset string A path of `assets` in plugin.toml
---@param path string
---@param options? IvPushOptions
---@return true? ok
---@return "no device"|"not found"|"failed"? reason
---@return string? message The device's message, with "failed"
function adbDeviceChannel.push(asset, path, options) end

---What a process writes, or a socket. Closes with `<close>`.
---@class IvReader
local IvReader = {}

---Waits for at least one byte.
---@param max? integer 65536 if not given
---@return string? bytes nil at the end
---@return "no device"|"failed"? reason
function IvReader:read(max) end

---Waits for a whole line, with no "\n" or "\r". A line longer than 64 KB comes
---in pieces.
---@return string? line nil at the end
---@return "no device"|"failed"? reason
function IvReader:readLine() end

---For `for line in r:lines() do`.
---@return fun(): string?
function IvReader:lines() end

---Closes the connection at once.
function IvReader:close() end

---A command of `adbDeviceChannel.spawn`. Closes with `<close>`.
---@class IvProcess
---@field stdout IvReader
---@field stderr IvReader Ends at once on a device with no shell protocol 2
local IvProcess = {}

---Waits while 1 MB waits to be sent.
---@param s string
---@return true? ok
---@return "no device"|"failed"|"closed"? reason
function IvProcess:write(s) end

---Ends the command's input.
function IvProcess:closeInput() end

---Waits for the end.
---@return integer? code nil with no shell protocol 2, or on an error
function IvProcess:wait() end

---Closes the connection at once.
function IvProcess:close() end

---A socket of `adbDeviceChannel.openTunnel`: a reader that writes too.
---@class IvSocket: IvReader
local IvSocket = {}

---@param s string
---@return true? ok
---@return "no device"|"failed"|"closed"? reason
function IvSocket:write(s) end

---The declared files of the plugin: `assets` in plugin.toml.
assets = {}

---Waits. A name that is not declared is an error.
---@param name string
---@return string? bytes
---@return "too large"|"not found"|"failed"? reason More than 1 MB is too large
function assets.read(name) end

---@class IvOverlayStyle: IvStyle
---@field alpha? number From 0 to 1. 1 if not given

---@class IvInputEvent
---@field kind "press"|"move"|"release"|"wheel"|"hover"
---@field x number Display pixels
---@field y number Display pixels
---@field steps? number For "wheel"

---The input of the first mirror, which goes to the plugin and not to the
---device. Ends with `<close>`.
---@class IvCapture
local IvCapture = {}

---Waits for the next event.
---@return IvInputEvent? event
---@return "cancelled"|"no device"? reason
function IvCapture:next() end

function IvCapture:release() end

---@class IvRegion
---@field x number
---@field y number
---@field w number
---@field h number

---Shapes and input over the picture of one mirror, in display pixels. Each
---call works on the shapes of this plugin. Call them with a dot:
---`firstMirrorWindowsOverlay.rect(...)`. When the mirror stops, the shapes go
---and a capture ends with "no device"; the handlers stay.
---@class IvOverlay
local IvOverlay = {}

---@return number? width nil with no picture
---@return number? height
function IvOverlay.size() end

---@return number? x nil when the mouse is not over the picture
---@return number? y
function IvOverlay.pointer() end

---`f(w, h)` runs as a task when the display size of the mirror changes. The
---shapes of the overlay are gone then.
---@param f fun(w: number, h: number)
function IvOverlay.onResize(f) end

function IvOverlay.clear() end

---@param style? IvOverlayStyle
function IvOverlay.line(x1, y1, x2, y2, style) end

---@param style? IvOverlayStyle
function IvOverlay.rect(x, y, w, h, style) end

---@param style? IvOverlayStyle
function IvOverlay.circle(x, y, r, style) end

---Its top left corner at `x`, `y`.
---@param style? IvOverlayStyle
function IvOverlay.text(x, y, s, style) end

---@param shown boolean
function IvOverlay.setVisible(shown) end

---Watches each event that goes to the device. `nil` stops the watch.
---@param f? fun(event: IvInputEvent)
function IvOverlay.onInput(f) end

---Waits.
---@return IvCapture? capture
---@return "busy"|"no device"? reason
function IvOverlay.capture() end

---Waits for the user to drag a rectangle.
---@return IvRegion? region
---@return "busy"|"cancelled"|"no device"? reason
function IvOverlay.selectRegion() end

---Waits for the user to click a point.
---@return number? x
---@return number|"busy"|"cancelled"|"no device"? y Or the reason
function IvOverlay.selectPoint() end

---The overlay of the first mirror.
---@type IvOverlay
firstMirrorWindowsOverlay = {}

---The overlay of the second mirror. A card picks the overlay of its mirror:
---`channel == scrcpyChannel and firstMirrorWindowsOverlay or
---secondMirrorWindowsOverlay`.
---@type IvOverlay
secondMirrorWindowsOverlay = {}

-- Helpers -------------------------------------------------------------------

---@class IvSpawnOptions
---@field cwd? string The folder where it starts. A relative one is in the plugin's folder. Default: the plugin's folder
---@field env? table<string, string> Names and values added to the app's environment

---A program or a Worker that a plugin starts, and talks to in bytes. Closes
---with `<close>`, which ends it.
---@class IvHelper
local IvHelper = {}

---Waits while 16 MB wait to go.
---@param bytes string
---@return true? ok
---@return "failed"|"closed"? reason
function IvHelper:write(bytes) end

---Waits for at least one byte of the output.
---@param max? integer 65536 if not given
---@return string? bytes nil at the end
---@return "failed"? reason
function IvHelper:read(max) end

---Waits for all n bytes of the output.
---@param n integer From 1 to 16 MB
---@return string? bytes nil if the helper ends first
---@return "failed"? reason
function IvHelper:readExactly(n) end

---Waits for a whole line of the output, with no "\n" or "\r".
---@return string? line nil at the end
---@return "failed"? reason
function IvHelper:readLine() end

---For `for line in h:lines() do`.
---@return fun(): string?
function IvHelper:lines() end

---The helper sees the end of its input, after the bytes before it.
function IvHelper:closeInput() end

---Waits for the end.
---@return integer? code nil if it did not end by itself
---@return "failed"? reason
---@return string? message
function IvHelper:wait() end

---Ends the helper at once, and the programs that it started.
function IvHelper:kill() end

---The only method that also works after the app owns the helper.
---@return boolean running true until it ends
function IvHelper:running() end

---Helpers. The error output of each helper goes to the plugin log, line by
---line. A plugin has 4 helpers at once; the app has 16.
helper = {}

---Desktop only: nil on the web. Waits. Finds `program` in this order: a full
---path; a path in `assets` of plugin.toml, in the plugin's folder; a name with
---no "/" on PATH (with PATHEXT on Windows). A `.sh` starts with /bin/sh
---(Windows: sh on PATH), a `.ps1` with PowerShell.
---@param program string
---@param args? string[]
---@param opts? IvSpawnOptions
---@return IvHelper? helper
---@return "not found"|"busy"|"failed"? reason
---@return string? message Where the app looked, or the system's message
function helper.spawnProcess(program, args, opts) end

---The web only: nil on desktop. Waits. Starts `script`, a `.js` file of
---`assets`, in a Worker of the page. Its first message is `{ args, assets }`:
---`assets` has a URL for each asset of a plugin that a site offers. Each
---message of the Worker (an ArrayBuffer, a typed array or a string) adds its
---bytes to the output; `write` posts an ArrayBuffer; `closeInput` posts null.
---Its `console.error` goes to the plugin log. `close()` ends it with the code
---0; an error that it does not catch ends it with "failed".
---@param script string
---@param args? string[]
---@return IvHelper? helper
---@return "not found"|"busy"|"failed"? reason
---@return string? message
function helper.spawnWorker(script, args) end
