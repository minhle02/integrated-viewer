---@meta
-- The plugin API of the app, for lua-language-server. It describes; it never
-- runs. See docs/features/plugin-platform/DESIGN.md, section 2. The names of
-- keys and icons are in iv-names.lua, which scripts/generate_plugin_types.py
-- makes. A call that waits works only in a task: outside one, it is an error.

-- Actions -------------------------------------------------------------------

---@alias IvKeyAction "down"|"up"|"press"
---@alias IvTouchAction "down"|"move"|"up"
---@alias IvDirection "up"|"up-right"|"right"|"down-right"|"down"|"down-left"|"left"|"up-left"

---A key: down on press, up on release. For `rotate`: down and up.
---@class IvKeyForm
---@field key IvKeyName|integer

---A shell command: runs on press. Nothing on release.
---@class IvShellForm
---@field shell string

---What a part does. A key goes to the card's mirror, a shell command to
---`adbDeviceChannel`.
---@alias IvAction fun()|IvKeyForm|IvShellForm

-- Components ----------------------------------------------------------------

---A component, made by one of the `ui` constructors.
---@class IvComponent

---@class IvIconButtonSpec
---@field icon IvIconName Lucide's name
---@field text string Short. Shown in capitals under the icon
---@field key? IvKeyName|integer Down on press, up on release
---@field shell? string Runs on press
---@field onPressed? fun() Runs when the user presses the button. Not with `key` or `shell`
---@field onReleased? fun() Runs when the user lets the button go. Can go with `key` or `shell`

---The ring: one action for each direction, or a function of the steps.
---@class IvRotateForm
---@field cw IvAction Clockwise
---@field ccw IvAction Counter-clockwise

---The two functions of a part that is held. Each one is optional.
---@class IvPressedForm
---@field onPressed? fun() Runs on press
---@field onReleased? fun() Runs on release

---The two functions of a nudge. They get the direction.
---@class IvNudgePressedForm
---@field onPressed? fun(direction: IvDirection)
---@field onReleased? fun(direction: IvDirection)

---@class IvNudgeForm
---@field up? IvAction|IvNudgePressedForm
---@field ["up-right"]? IvAction|IvNudgePressedForm
---@field right? IvAction|IvNudgePressedForm
---@field ["down-right"]? IvAction|IvNudgePressedForm
---@field down? IvAction|IvNudgePressedForm
---@field ["down-left"]? IvAction|IvNudgePressedForm
---@field left? IvAction|IvNudgePressedForm
---@field ["up-left"]? IvAction|IvNudgePressedForm

---@class IvRotaryControlSpec
---@field nudges? 4|8 8 if not given
---@field size? number The diameter. 160 if not given
---@field center? IvKeyForm|IvShellForm|IvPressedForm|fun(pressed: boolean) A function is called on press and on release
---@field rotate? IvRotateForm|fun(steps: integer) +1 is clockwise, -1 counter-clockwise
---@field nudge? IvNudgeForm|IvNudgePressedForm|fun(direction: IvDirection, pressed: boolean)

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

---@class IvMirrorPluginCardSpec
---@field build fun(card: IvCard, scrcpyChannel: IvScrcpyChannel) A task, each time that the mirror starts. The card's tasks end when the mirror stops

---The plugin: its name, its title, and the register calls.
---@class IvPlugin
---@field name string The name of plugin.toml
---@field title string The title of plugin.toml, or the name
plugin = {}

---Gives the plugin a card on each mirror's panel. Only while the plugin loads,
---and once.
---@param spec IvMirrorPluginCardSpec
function plugin.registerMirrorPluginCard(spec) end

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

---Facts about the app.
---@class IvSystem
---@field platform "macos"|"windows"|"linux"|"web"
system = {}

---Loads a Lua file of the plugin once, and gives what it returned. Dots are
---folders: "gen.schema" is the file gen/schema.lua. The file must be in `files`
---of plugin.toml.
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
---@param x number Display pixels, as `mirrorOverlay.size()` gives them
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

---Shapes over the first mirror, in display pixels. Each call works on the
---shapes of this plugin.
mirrorOverlay = {}

---@return number? width nil with no picture
---@return number? height
function mirrorOverlay.size() end

---@return number? x nil when the mouse is not over the picture
---@return number? y
function mirrorOverlay.pointer() end

---`f(w, h)` runs as a task when the display size changes.
---@param f fun(w: number, h: number)
function mirrorOverlay.onResize(f) end

function mirrorOverlay.clear() end

---@param style? IvOverlayStyle
function mirrorOverlay.line(x1, y1, x2, y2, style) end

---@param style? IvOverlayStyle
function mirrorOverlay.rect(x, y, w, h, style) end

---@param style? IvOverlayStyle
function mirrorOverlay.circle(x, y, r, style) end

---Its top left corner at `x`, `y`.
---@param style? IvOverlayStyle
function mirrorOverlay.text(x, y, s, style) end

---@param shown boolean
function mirrorOverlay.setVisible(shown) end

---Watches each event that goes to the device. `nil` stops the watch.
---@param f? fun(event: IvInputEvent)
function mirrorOverlay.onInput(f) end

---Waits.
---@return IvCapture? capture
---@return "busy"|"no device"? reason
function mirrorOverlay.capture() end

---Waits for the user to drag a rectangle.
---@return IvRegion? region
---@return "busy"|"cancelled"|"no device"? reason
function mirrorOverlay.selectRegion() end

---Waits for the user to click a point.
---@return number? x
---@return number|"busy"|"cancelled"|"no device"? y Or the reason
function mirrorOverlay.selectPoint() end
