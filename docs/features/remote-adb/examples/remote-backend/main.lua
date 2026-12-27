-- The ADB server of a remote backend: an ADB source for the Settings page, over tunnel.py. The
-- tunnel is that of the v3 remote client. It needs uv, which gets the packages of the script on
-- the first run.
plugin.registerOption{
  key = "server", type = "string", default = "http://127.0.0.1:7878",
  title = "Backend URL",
  description = "The base address of the backend. A change takes effect at the next connect.",
}
plugin.registerOption{
  key = "transport", type = "choice", default = "websocket",
  choices = { "websocket", "webrtc", "auto" },
  title = "Transport",
  description = "auto: WebRTC, with WebSocket when WebRTC is busy or fails.",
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

plugin.registerAdbSource{
  id = "backend",
  title = "Remote backend",
  connect = function()
    local args = {
      "run", "--quiet", "--script", "tunnel.py",
      "--server", options.get("server"),
      "--transport", options.get("transport"),
    }
    if options.get("verify_tls") then
      args[#args + 1] = "--verify-tls"
    end
    return helper.spawnProcess(options.get("uv"), args)
  end,
}
