local lapis = require "lapis"
local sqlite = require "lsqlite3"
local app = lapis.Application()
app.Request = require "request"

local db = assert(sqlite.open(require("lapis.config").get().sqlite.database))
assert(db:exec([[
  CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT NOT NULL);
  INSERT INTO users VALUES (42, 'Ada'), (7, 'Lin');
]]) == sqlite.OK)
local lookup = assert(db:prepare("SELECT id, name FROM users WHERE id = ?"))

app:get("/users/:id", function(self)
  assert(lookup:bind_values(self.params.id) == sqlite.OK)
  local status = lookup:step()
  local user = status == sqlite.ROW and lookup:get_named_values()
  lookup:reset()
  if status == sqlite.DONE then return { status = 404, json = { error = "No such user" } } end
  if status ~= sqlite.ROW then error(db:errmsg()) end
  return { json = user }
end)

app:get("/visits", function(self)
  self.session.visits = (self.session.visits or 0) + 1
  return { json = { visits = self.session.visits } }
end)

app:get("/", function(self)
  self.title = "Lapis on FLua"
  return self:html(function()
    h1("Lapis on FLua")
    ul(function()
      for _, path in ipairs({ "/users/42", "/users/7", "/visits" }) do
        li(function() a({ href = path }, path) end)
      end
    end)
  end)
end)

function app:handle_404()
  return { status = 404, json = { error = "Route not found" } }
end

return app
