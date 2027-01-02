-- The ADB server and the shared mirrors of a remote backend: an ADB source and a mirror source for
-- the Settings page, over one tunnel.py. The tunnel is that of the v3 remote client. It needs uv,
-- which gets the packages of the script on the first run.
plugin.registerOption{
  key = "server", type = "string", default = "http://127.0.0.1:7878",
  title = "Backend URL",
  description = "The base address of the backend. A change takes effect at the next connect.",
}
plugin.registerOption{
  key = "transport", type = "choice", default = "websocket",
  choices = { "websocket", "webrtc", "auto" },
  title = "Transport",
  description = "auto: WebRTC, with WebSocket when WebRTC is busy or fails. "
    .. "The shared mirror needs WebRTC.",
}
plugin.registerOption{
  key = "verify_tls", type = "boolean", default = false,
  title = "Verify the certificate",
  description = "Off, as in the remote client: a proxy may sign certificates again.",
}
plugin.registerOption{
  key = "uv", type = "string", default = "uv",
  title = "uv",
  description = "The uv program. Give its full path if the app does not find it.",
}

-- Both sources use one helper, and so one connection to the backend. The app calls connect for each
-- source, and ends the helper when no source uses it.
local tunnel, tunnelArgs

local function connect()
  local args = {
    "run", "--quiet", "--script", "tunnel.py",
    "--server", options.get("server"),
    "--transport", options.get("transport"),
  }
  if options.get("verify_tls") then
    args[#args + 1] = "--verify-tls"
  end
  local wanted = table.concat(args, "\n")
  if not (tunnel and tunnel:running() and tunnelArgs == wanted) then
    local started, why = helper.spawnProcess(options.get("uv"), args)
    if not started then
      return nil, why
    end
    tunnel, tunnelArgs = started, wanted
  end
  return tunnel
end

plugin.registerAdbSource{ id = "backend", title = "Remote backend", connect = connect }
-- The devices of the mirror are those of the backend, so the ADB source goes with it.
plugin.registerMirrorSource{
  id = "backend", title = "Remote backend", connect = connect, adbSource = "backend",
}
