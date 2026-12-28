local lapis = require "lapis"
local http = require "http.server"
http.serve(lapis.load_app("app"), require("lapis.config").get())
