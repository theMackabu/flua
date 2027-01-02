static const char *flua_suffix_start(MatchState *ms, const char *s, const char *p) {
  ptrdiff_t bytes = ms->p_end - p;
  if (bytes < 1 || bytes > ms->matchdepth || bytes >= ms->src_end - s || ms->p_end[-1] != '$') return s;

  const char *end = ms->p_end - 1;
  ptrdiff_t width = 0;
  while (p < end) {
    switch (*p++) {
    case L_ESC:
      if (p == end || *p == 'b' || *p == 'f' || (*p >= '0' && *p <= '9')) return s;
      p++;
      break;
    case '(':
    case ')':
    case '[':
    case '*':
    case '-':
    case '+':
      return s;
    }
    width++;
    if (p < end && *p == '?') p++;
  }
  return ms->src_end - width;
}

static const char *flua_repeat_end(MatchState *ms, const char *s, const char *p, const char *ep, const char *limit) {
  if (*p == '.') return limit;
  if (*p != L_ESC && *p != '[') {
    while (s < limit && *s == *p)
      s++;
  } else {
    while (s < limit && singlematch(ms, s, p, ep))
      s++;
  }
  return s;
}

static const char *max_expand(MatchState *ms, const char *s, const char *p, const char *ep) {
  const char *limit = flua_suffix_start(ms, s, ep + 1);
  const char *next = flua_repeat_end(ms, s, p, ep, ms->src_end);
  if (next < limit) return NULL;
  for (;;) {
    const char *result = match(ms, next, ep + 1);
    if (result || next == limit) return result;
    next--;
  }
}

static const char *min_expand(MatchState *ms, const char *s, const char *p, const char *ep) {
  const char *limit = flua_suffix_start(ms, s, ep + 1);
  if (s < limit && flua_repeat_end(ms, s, p, ep, limit) != limit) return NULL;
  for (;;) {
    const char *result = match(ms, limit, ep + 1);
    if (result || !singlematch(ms, limit, p, ep)) return result;
    limit++;
  }
}
