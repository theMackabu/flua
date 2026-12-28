#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <lauxlib.h>
#include <lua.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { CLIENTS = 256, MAX_HEAD = 16384, MAX_HEADERS = 64, IDLE_MS = 5000 };
typedef struct {
  char input[MAX_HEAD], ip[INET_ADDRSTRLEN];
  size_t used, scanned;
  long long deadline;
  char *buf;
  size_t len, cap, sent;
  int close_after, rejected;
} Client;

static long long now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void append(lua_State *L, Client *c, const char *s, size_t n) {
  if (n > 16 * 1024 * 1024 - c->len) luaL_error(L, "response too large");
  if (c->len + n > c->cap) {
    size_t cap = c->cap ? c->cap : 512;
    while (cap < c->len + n)
      cap *= 2;
    char *buf = realloc(c->buf, cap);
    if (!buf) luaL_error(L, "out of memory writing response");
    c->buf = buf;
    c->cap = cap;
  }
  memcpy(c->buf + c->len, s, n);
  c->len += n;
}
#define literal(L, c, s) append((L), (c), (s), sizeof(s) - 1)

static int has_token(const char *s, const char *word) {
  size_t n = strlen(word);
  while (*s) {
    s += strspn(s, " \t,");
    size_t len = strcspn(s, " \t,");
    if (len == n && strncasecmp(s, word, n) == 0) return 1;
    s += len;
  }
  return 0;
}

static const char *reason(int code) {
  switch (code) {
  case 200:
    return "OK";
  case 400:
    return "Bad Request";
  case 404:
    return "Not Found";
  case 405:
    return "Method Not Allowed";
  case 431:
    return "Request Header Fields Too Large";
  case 500:
    return "Internal Server Error";
  default:
    return "Response";
  }
}

static void status_line(lua_State *L, Client *c, int code, int v11) {
  if (v11) literal(L, c, "HTTP/1.1 ");
  else literal(L, c, "HTTP/1.0 ");
  if (code == 200) literal(L, c, "200 OK\r\n");
  else {
    char line[80];
    int n = snprintf(line, sizeof line, "%d %s\r\n", code, reason(code));
    append(L, c, line, n);
  }
}

static void reject(lua_State *L, Client *c, int code) {
  status_line(L, c, code, 1);
  if (code == 405) literal(L, c, "Allow: GET\r\n");
  literal(L, c, "Content-Length: 0\r\nConnection: close\r\n\r\n");
  c->close_after = c->rejected = 1;
}

static void response_header(lua_State *L, Client *c, const char *name) {
  size_t n;
  const char *s = luaL_checklstring(L, -1, &n);
  if (strpbrk(name, "\r\n:") || memchr(s, '\r', n) || memchr(s, '\n', n)) luaL_error(L, "invalid response header");
  if (!strcasecmp(name, "Connection")) {
    if (has_token(s, "close")) c->close_after = 1;
  } else if (strcasecmp(name, "Content-Length") && strcasecmp(name, "Transfer-Encoding")) {
    append(L, c, name, strlen(name));
    literal(L, c, ": ");
    append(L, c, s, n);
    literal(L, c, "\r\n");
  }
}

static void response(lua_State *L, Client *c, int v11) {
  int status = luaL_checkinteger(L, 1);
  luaL_checktype(L, 2, LUA_TTABLE);
  size_t length;
  const char *body = luaL_checklstring(L, 3, &length);
  status_line(L, c, status, v11);
  lua_pushnil(L);
  while (lua_next(L, 2)) {
    luaL_checktype(L, -2, LUA_TSTRING);
    const char *name = lua_tostring(L, -2);
    if (lua_istable(L, -1)) {
      size_t count = lua_rawlen(L, -1);
      for (size_t i = 1; i <= count; i++) {
        lua_rawgeti(L, -1, i);
        response_header(L, c, name);
        lua_pop(L, 1);
      }
    } else response_header(L, c, name);
    lua_pop(L, 1);
  }
  literal(L, c, "Content-Length: ");
  char num[32];
  char *end = num + sizeof num, *p = end;
  size_t v = length;
  do {
    *--p = '0' + v % 10;
    v /= 10;
  } while (v);
  append(L, c, p, end - p);
  if (c->close_after) literal(L, c, "\r\nConnection: close\r\n\r\n");
  else literal(L, c, "\r\nConnection: keep-alive\r\n\r\n");
  append(L, c, body, length);
}

static void header(lua_State *L, const char *key, const char *value) {
  int type = lua_getfield(L, 3, key);
  if (type == LUA_TTABLE) {
    lua_pushstring(L, value);
    lua_rawseti(L, -2, lua_rawlen(L, -2) + 1);
    lua_pop(L, 1);
  } else {
    if (type == LUA_TNIL) {
      lua_pop(L, 1);
      lua_pushstring(L, value);
    } else {
      lua_createtable(L, 2, 0);
      lua_insert(L, -2);
      lua_rawseti(L, -2, 1);
      lua_pushstring(L, value);
      lua_rawseti(L, -2, 2);
    }
    lua_setfield(L, 3, key);
  }
}

static int request(lua_State *L) {
  Client *c = lua_touserdata(L, 1);
  char *s = lua_touserdata(L, 2);
  size_t len = lua_tointeger(L, 3);
  lua_settop(L, 0);
  if (!len || memchr(s, 0, len)) {
    reject(L, c, 400);
    return 0;
  }
  s[len] = 0;
  char *eol = strchr(s, '\r');
  if (!eol || eol[1] != '\n') {
    reject(L, c, 400);
    return 0;
  }
  *eol = 0;
  if (strncmp(s, "GET ", 4)) {
    reject(L, c, 405);
    return 0;
  }
  char *uri = s + 4, *space = strchr(uri, ' ');
  if (!space || *uri != '/' || strpbrk(uri, "\r\n\t")) {
    reject(L, c, 400);
    return 0;
  }
  *space = 0;
  int v11 = !strcmp(space + 1, "HTTP/1.1");
  if (!v11 && strcmp(space + 1, "HTTP/1.0")) {
    reject(L, c, 400);
    return 0;
  }

  lua_pushvalue(L, lua_upvalueindex(1));
  lua_pushlstring(L, uri, space - uri);
  lua_createtable(L, 0, 6);
  int count = 0, host = 0, keep = v11, close = 0;
  for (char *key = eol + 2; *key; key = eol + 2) {
    if (++count > MAX_HEADERS) {
      reject(L, c, 431);
      return 0;
    }
    eol = strchr(key, '\r');
    if (!eol || eol[1] != '\n') {
      reject(L, c, 400);
      return 0;
    }
    *eol = 0;
    char *value = strchr(key, ':');
    if (!value || key == value) {
      reject(L, c, 400);
      return 0;
    }
    *value++ = 0;
    for (char *p = key; *p; p++) {
      if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
      else if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || strchr("!#$%&'*+-.^_~|\x60", *p))) {
        reject(L, c, 400);
        return 0;
      }
    }
    while (*value == ' ' || *value == '\t')
      ++value;
    if (memchr(value, '\n', eol - value)) {
      reject(L, c, 400);
      return 0;
    }
    if (!strcmp(key, "host")) {
      if (host || !*value) {
        reject(L, c, 400);
        return 0;
      }
      host = 1;
      lua_pushstring(L, value);
      lua_setfield(L, 3, "host");
      continue;
    } else if (!strcmp(key, "connection")) {
      if (has_token(value, "close")) close = 1;
      if (has_token(value, "keep-alive")) keep = 1;
    } else if (!strcmp(key, "transfer-encoding")) {
      reject(L, c, 400);
      return 0;
    } else if (!strcmp(key, "content-length")) {
      const char *last = value + strspn(value, "0");
      if (last == value || last[strspn(last, " \t")]) {
        reject(L, c, 400);
        return 0;
      }
    }
    header(L, key, value);
  }
  if (v11 && !host) {
    reject(L, c, 400);
    return 0;
  }
  c->close_after = close || !keep;
  lua_pushstring(L, c->ip);
  lua_call(L, 3, 3);
  response(L, c, v11);
  return 0;
}

static int flush_client(Client *c, int fd) {
  while (c->sent < c->len) {
    ssize_t n = write(fd, c->buf + c->sent, c->len - c->sent);
    if (n > 0) c->sent += n;
    else if (n < 0 && errno == EINTR) continue;
    else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 1;
    else return 0;
  }
  c->len = c->sent = 0;
  if (c->rejected) {
    shutdown(fd, SHUT_WR);
    recv(fd, c->input, MAX_HEAD, 0);
  }
  return !c->close_after;
}

static int receive(lua_State *L, Client *c, int fd, long long now) {
  ssize_t got = read(fd, c->input + c->used, MAX_HEAD - c->used);
  if (got < 0) return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK;
  if (!got) return 0;
  c->used += got;
  size_t first = 0;
  for (size_t i = c->scanned; i + 3 < c->used; ++i) {
    if (c->input[i] != '\r' || memcmp(c->input + i, "\r\n\r\n", 4)) continue;
    size_t prior = c->len;
    lua_pushvalue(L, 2);
    lua_pushlightuserdata(L, c);
    lua_pushlightuserdata(L, c->input + first);
    lua_pushinteger(L, i + 2 - first);
    if (lua_pcall(L, 3, 0, 0) != LUA_OK) {
      const char *err = lua_tostring(L, -1);
      fprintf(stderr, "%s\n", err ? err : "HTTP dispatch failed");
      lua_pop(L, 1);
      c->len = prior;
      reject(L, c, 500);
    }
    first = i + 4;
    c->deadline = now + IDLE_MS;
    if (c->close_after) break;
    i += 3;
  }
  if (first) {
    c->used -= first;
    if (c->used) memmove(c->input, c->input + first, c->used);
  } else if (c->used == MAX_HEAD) reject(L, c, 431);
  c->scanned = c->used > 3 ? c->used - 3 : 0;
  return !c->len || flush_client(c, fd);
}

static void release(Client *c, int fd) {
  close(fd);
  free(c->buf);
  free(c);
}

static int run(lua_State *L) {
  int listener = luaL_checkinteger(L, 1);
  luaL_checktype(L, 2, LUA_TFUNCTION);
  lua_settop(L, 2);
  lua_pushcclosure(L, request, 1);
  struct pollfd fds[CLIENTS + 1];
  Client *clients[CLIENTS + 1];
  int count = 0;
  long long now = now_ms();
  for (;;) {
    fds[0].fd = count < CLIENTS ? listener : -1;
    fds[0].events = POLLIN;
    long long nearest = now + IDLE_MS;
    for (int i = 1; i <= count; i++)
      if (clients[i]->deadline < nearest) nearest = clients[i]->deadline;
    int wait = count ? (nearest > now ? (int)(nearest - now) : 0) : -1;
    if (poll(fds, count + 1, wait) < 0) {
      if (errno == EINTR) {
        now = now_ms();
        continue;
      }
      break;
    }
    now = now_ms();
    for (int i = count; i > 0; i--) {
      Client *c = clients[i];
      short flags = fds[i].revents;
      int alive = now < c->deadline && !(flags & (POLLERR | POLLNVAL));
      if (alive && (flags & POLLOUT)) alive = flush_client(c, fds[i].fd);
      else if (alive && (flags & POLLIN)) alive = receive(L, c, fds[i].fd, now);
      else if (flags & POLLHUP) alive = 0;
      if (alive) fds[i].events = c->len ? POLLOUT : POLLIN;
      else {
        release(c, fds[i].fd);
        fds[i] = fds[count];
        clients[i] = clients[count];
        count--;
      }
    }
    if (fds[0].revents & (POLLERR | POLLNVAL | POLLHUP)) break;
    if (fds[0].revents & POLLIN) {
      for (int batch = 0; count < CLIENTS && batch < 16; batch++) {
        struct sockaddr_in addr;
        socklen_t size = sizeof addr;
        int fd = accept(listener, (struct sockaddr *)&addr, &size);
        if (fd < 0) break;
        if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
          close(fd);
          continue;
        }
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        Client *c = calloc(1, sizeof *c);
        if (!c) {
          close(fd);
          break;
        }
        inet_ntop(AF_INET, &addr.sin_addr, c->ip, sizeof c->ip);
        c->deadline = now + IDLE_MS;
        if (!receive(L, c, fd, now)) {
          release(c, fd);
          continue;
        }
        clients[++count] = c;
        fds[count].fd = fd;
        fds[count].events = c->len ? POLLOUT : POLLIN;
      }
    }
  }
  for (int i = 1; i <= count; i++)
    release(clients[i], fds[i].fd);
  return luaL_error(L, "HTTP listener failed");
}

int luaopen_http_loop(lua_State *L) {
  lua_newtable(L);
  lua_pushcfunction(L, run);
  lua_setfield(L, -2, "run");
  return 1;
}
