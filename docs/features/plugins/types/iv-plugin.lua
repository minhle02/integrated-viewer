---@meta
-- The plugin API of the scrcpy viewer, for lua-language-server. It describes;
-- it never runs. See docs/features/plugins/DESIGN.md, section 3.3. The names of
-- keys and icons are in iv-names.lua, which scripts/generate_plugin_types.py
-- makes.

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

---What a part does. A function gets `dev`.
---@alias IvAction fun(dev: IvDev)|IvKeyForm|IvShellForm

-- The device ----------------------------------------------------------------

---The device. Each call returns at once; the work is done after the frame.
---@class IvDev
dev = {}

---Sends a key through the mirror's control connection.
---@param code IvKeyName|integer Android's name with no `KEYCODE_`, or the number
---@param action? IvKeyAction "press" (down, then up) if not given
function dev.key(code, action) end

---Puts a finger on the screen, through the mirror's control connection.
---API 2: `x` and `y` are display pixels, as `overlay.size()` gives them. Out
---of the display: moved to the edge.
---@param action IvTouchAction
---@param x number API 1: from 0 (left) to 1 (right) of the screen
---@param y number API 1: from 0 (top) to 1 (bottom) of the screen
---@param finger? integer From 0 to 9. 0 if not given
function dev.touch(action, x, y, finger) end

---Types UTF-8 text on the device. Longer than 300 bytes: sent in pieces.
---@param s string
function dev.text(s) end

---Runs a shell command on the device, after the commands before it of this
---plugin. Its output goes to the app's log. It has a limit of 30 s.
---@param command string
function dev.shell(command) end

---Runs a shell command on the device, as `dev.shell` does, and does not wait.
---A later frame calls `callback` with what the command wrote (cut at 64 KB), or
---with `nil` and the reason. The command has 500 ms from the moment that it
---starts. The commands before it run first.
---@param command string
---@param callback fun(output: string?, err: "timeout"|"no device"|"failed"?)
---@return boolean accepted false, "busy" if 16 commands wait for their answer
---@return "busy"? reason
---@overload fun(command: string, options?: IvExecOptions): output: string?, reason: "timeout"|"no device"|"failed"?
function dev.exec(command, callback) end

---API 2: `dev.exec` waits in a task, and takes these options, not a callback.
---@class IvExecOptions
---@field timeout? integer From 1 to 10000 ms. 500 if not given

-- Components ----------------------------------------------------------------

---A component, made by one of the `ui` constructors.
---@class IvComponent

---@class IvIconButtonSpec
---@field icon IvIconName Lucide's name
---@field text string Short. Shown in capitals under the icon
---@field key? IvKeyName|integer Down on press, up on release
---@field shell? string Runs on press
---@field onPressed? fun(dev: IvDev) Runs when the user presses the button. Not with `key` or `shell`
---@field onReleased? fun(dev: IvDev) Runs when the user lets the button go. Can go with `key` or `shell`

---The ring: one action for each direction, or a function of the steps.
---@class IvRotateForm
---@field cw IvAction Clockwise
---@field ccw IvAction Counter-clockwise

---The two functions of a part that is held. Each one is optional.
---@class IvPressedForm
---@field onPressed? fun(dev: IvDev) Runs on press
---@field onReleased? fun(dev: IvDev) Runs on release

---The two functions of a nudge. They get the direction.
---@class IvNudgePressedForm
---@field onPressed? fun(dev: IvDev, direction: IvDirection)
---@field onReleased? fun(dev: IvDev, direction: IvDirection)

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
---@field center? IvKeyForm|IvShellForm|IvPressedForm|fun(dev: IvDev, pressed: boolean) A function is called on press and on release
---@field rotate? IvRotateForm|fun(dev: IvDev, steps: integer) +1 is clockwise, -1 counter-clockwise
---@field nudge? IvNudgeForm|IvNudgePressedForm|fun(dev: IvDev, direction: IvDirection, pressed: boolean)

---@class IvGridLayoutSpec
---@field rows integer
---@field cols integer
---@field title? string Shown over the grid, in small capitals

---@class IvGridLayout: IvComponent
local IvGridLayout = {}

---Puts a component in a cell. Rows and columns count from 0.
---@param row integer
---@param col integer
---@param component IvComponent
function IvGridLayout:at(row, col, component) end

---@class IvSliderSpec
---@field min number The least value. Less than `max`
---@field max number The greatest value
---@field step number More than 0, and at most `max - min`. The buttons move the value by it, and the drag stops at each step
---@field value? number The first value. Made to fit like `setValue`. `min` if not given
---@field onChanged? fun(dev: IvDev, value: number) Called when the user changes the value, with the new value. Not called by `setValue`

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
---@field draw fun(ui: IvUi, dev: IvDev) Called each frame
---@field release_all? fun(dev: IvDev) Called when the app releases what is held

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

-- panel ---------------------------------------------------------------------

---The plugin's card.
---@class IvPanel
panel = {}

---Adds a component to the card, under the one before.
---@param component IvComponent
function panel.add(component) end

-- API 2 -----------------------------------------------------------------------
-- With `api = 2` in plugin.toml. A call that waits works only in a task:
-- outside one, it is an error.

---API 2. A function that runs apart, in turns with the other tasks.
---@class IvTask
local IvTask = {}

---API 2. Waits for the task to end.
---@return any ... What its function returned, or nil and "cancelled"
function IvTask:await() end

---API 2. Ends the task. Its `<close>` variables run.
function IvTask:cancel() end

---API 2.
---@return boolean done
function IvTask:done() end

---API 2. Tasks.
task = {}

---API 2. Starts `f(...)` as a task, at the next frame.
---@param f function
---@return IvTask? task nil, "busy" with 64 tasks
---@return "busy"? reason
function task.spawn(f, ...) end

---API 2. Waits. 0 waits for the next frame.
---@param ms number
function task.sleep(ms) end

---API 2. Milliseconds from a fixed point. It only goes up.
---@return integer
function task.now() end

---API 2. `true` while a mirror runs.
---@return boolean
function dev.ready() end

---API 2. Waits. Runs a command with no time limit, on a connection of its own.
---@param command string
---@return IvProcess? process
---@return "busy"|"no device"|"failed"? reason
---@return string? message The device's message, with "failed"
function dev.spawn(command) end

---API 2. Waits. A socket of the device: "tcp:<1-65535>" or
---"localabstract:<name>". Another form is an error.
---@param address string
---@return IvSocket? socket
---@return "busy"|"no device"|"failed"? reason
---@return string? message The device's message, such as "connection refused"
function dev.connect(address) end

---@class IvPushOptions
---@field mode? string Octal, 3 or 4 digits. "644" if not given

---API 2. Waits. Copies a declared asset to `path` on the device.
---@param asset string A path of `assets` in plugin.toml
---@param path string
---@param options? IvPushOptions
---@return true? ok
---@return "no device"|"not found"|"failed"? reason
---@return string? message The device's message, with "failed"
function dev.push(asset, path, options) end

---API 2. What a process writes, or a socket. Closes with `<close>`.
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

---API 2. A command of `dev.spawn`. Closes with `<close>`.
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

---API 2. A socket of `dev.connect`: a reader that writes too.
---@class IvSocket: IvReader
local IvSocket = {}

---@param s string
---@return true? ok
---@return "no device"|"failed"|"closed"? reason
function IvSocket:write(s) end

---API 2. The declared files of the plugin: `assets` in plugin.toml.
assets = {}

---API 2. Waits. A name that is not declared is an error.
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

---API 2. The input of the mirror, which goes to the plugin and not to the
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

---API 2. Shapes over the mirror, in display pixels. Each call works on the
---shapes of this plugin.
overlay = {}

---@return number? width nil with no picture
---@return number? height
function overlay.size() end

---@return number? x nil when the mouse is not over the picture
---@return number? y
function overlay.pointer() end

---`f(w, h)` runs as a task when the display size changes.
---@param f fun(w: number, h: number)
function overlay.onResize(f) end

function overlay.clear() end

---@param style? IvOverlayStyle
function overlay.line(x1, y1, x2, y2, style) end

---@param style? IvOverlayStyle
function overlay.rect(x, y, w, h, style) end

---@param style? IvOverlayStyle
function overlay.circle(x, y, r, style) end

---Its top left corner at `x`, `y`.
---@param style? IvOverlayStyle
function overlay.text(x, y, s, style) end

---@param shown boolean
function overlay.setVisible(shown) end

---Watches each event that goes to the device. `nil` stops the watch.
---@param f? fun(event: IvInputEvent)
function overlay.onInput(f) end

---Waits.
---@return IvCapture? capture
---@return "busy"|"no device"? reason
function overlay.capture() end

---Waits for the user to drag a rectangle.
---@return IvRegion? region
---@return "busy"|"cancelled"|"no device"? reason
function overlay.selectRegion() end

---Waits for the user to click a point.
---@return number? x
---@return number|"busy"|"cancelled"|"no device"? y Or the reason
function overlay.selectPoint() end
