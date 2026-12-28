local Request = require "lapis.request"
local parent = Request.support
local next, pairs, rawget, setmetatable = next, pairs, rawget, setmetatable
local write = Request.__base.write
local encode = require("cjson").encode
local support = setmetatable({}, { __index = parent })
local class = { support = support }
local function index(r, field)
  if field == "cookies" then parent.load_cookies(r); return r.cookies end
  if field == "session" then parent.load_session(r); return r.session end
  if field == "buffer" then r.buffer = {}; return r.buffer end
  return Request.__base[field]
end
local mt = { __index = index }

function support.add_params(r, params, source)
  if source == "url_params" then
    r.url_params = params
    for k, v in pairs(params) do r.params[k] = v end
    return
  end
  if (source == "GET" or source == "POST") and not next(params) then return end
  return parent.add_params(r, params, source)
end

function support.write_session(r)
  if rawget(r, "session") then return parent.write_session(r) end
end
function support.write_cookies(r)
  if rawget(r, "cookies") then return parent.write_cookies(r) end
end

function support.render(r)
  local opts = r.options
  if opts.json == nil or opts.skip_render or opts.headers or
      rawget(r, "session") or rawget(r, "cookies") then
    return parent.render(r)
  end
  local res = r.res
  res.status = opts.status
  res.headers["Content-Type"] = opts.content_type or "application/json"
  res.content = encode(opts.json)
  opts.layout = false
end

return function(app, req, res)
  return setmetatable({
    __class = class, app = app, req = req, res = res, write = write,
    params = {}, options = {}, GET=req.params_get, POST=req.params_post
  }, mt)
end
