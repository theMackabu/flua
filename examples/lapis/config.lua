require("lapis.config")("development", {
  server = "loopback", code_cache = "on", logging = false,
  bind_host = "127.0.0.1", port = tonumber(arg[1]) or 3000,
  sqlite = { database = ":memory:" },
  hmac_digest = "sha256",
  secret = "local demo fixture only"
})
