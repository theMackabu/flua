local socket = require "socket"
local http = require "http.loop"
local parse_query = require("lapis.util").parse_query_string

local header_mt = {
  __index = function(t, key) return rawget(t, key:lower()) end
}

local function add_header(res, name, value)
  local h = res.headers
  local old = h[name]
  if old == nil then h[name] = value
  elseif type(old) == "table" then old[#old+1] = value
  else h[name] = {old, value} end
end

local function empty_body() return "" end

local function handler(app)
  return function(uri, headers, addr)
    local path, query, params = uri, nil, nil
    local q = uri:find("?", 1, true)
    if q then
      path, query = uri:sub(1, q-1), uri:sub(q+1)
      params = parse_query(query) or {}
      for i = #params, 1, -1 do params[i] = nil end
    end
    local authority = headers.host or "localhost"
    local host, port = authority, nil
    local colon = authority:find(":", 1, true)
    if colon then
      host = authority:sub(1, colon-1)
      port = authority:sub(colon+1)
    end
    local req = {
      cmd_mth="GET", method="GET", cmd_url=uri, request_uri=uri,
      scheme="http", remote_addr=addr, port=port,
      headers=setmetatable(headers, header_mt), read_body_as_string=empty_body,
      params_get=params or {}, params_post={},
      parsed_url={scheme="http", path=path, query=query, host=host, port=port}
    }
    local res = {req=req, headers={}, add_header=add_header}
    app:dispatch(req, res)
    return res.status or 200, res.headers, res.content or ""
  end
end

local function serve(app, opts)
  assert(opts.bind_host == "127.0.0.1")
  local listener = assert(socket.bind(opts.bind_host, opts.port, 256))
  listener:settimeout(0)
  local ip, port = listener:getsockname()
  io.stdout:setvbuf("no")
  print("Listening on http://" .. ip .. ":" .. port)
  http.run(listener:getfd(), handler(app))
  listener:close()
end
return {serve=serve, handler=handler}
