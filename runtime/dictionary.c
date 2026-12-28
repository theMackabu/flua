typedef struct {
  uint64_t hash;
  size_t start, length;
  long long value;
} FluaEntry;

typedef struct {
  FluaEntry *entries;
  size_t count, capacity;
  unsigned char *bytes;
  size_t used, space;
} FluaDict;

static void flua_dict_failure(void) {
  fputs("flua: cannot allocate dictionary\n", stderr);
  exit(1);
}

static void *flua_dict_memory(size_t bytes) {
  void *p = malloc(bytes);
  if (!p) flua_dict_failure();
#ifdef FLUA_PROFILE
  flua_allocated(bytes);
#endif
  return p;
}

static void flua_dict_free(void *p, size_t bytes) {
  if (!p) return;
#ifdef FLUA_PROFILE
  flua_released(bytes);
#else
  (void)bytes;
#endif
  free(p);
}

FluaDict *flua_dict_new(void) {
  FluaDict *t = flua_dict_memory(sizeof(FluaDict));
  memset(t, 0, sizeof(*t));
  return t;
}

void flua_dict_drop(FluaDict *t) {
  flua_dict_free(t->entries, t->capacity * sizeof(FluaEntry));
  flua_dict_free(t->bytes, t->space);
  flua_dict_free(t, sizeof(*t));
}

static unsigned char flua_dict_case(unsigned char byte, int mode) {
  return mode == 1 ? (unsigned char)toupper(byte) : mode == 2 ? (unsigned char)tolower(byte) : byte;
}

static uint64_t flua_dict_hash(const unsigned char *bytes, size_t n, int mode) {
  uint64_t hash = 14695981039346656037ULL;
  for (size_t j = 0; j < n; ++j)
    hash = (hash ^ flua_dict_case(bytes[j], mode)) * 1099511628211ULL;
  return hash ? hash : 1;
}
static int flua_dict_equal(const unsigned char *stored, const unsigned char *key, size_t n, int mode) {
  if (!mode) return memcmp(stored, key, n) == 0;
  for (size_t j = 0; j < n; ++j)
    if (stored[j] != flua_dict_case(key[j], mode)) return 0;
  return 1;
}

static FluaEntry *flua_dict_slot(FluaDict *t, const unsigned char *bytes, size_t n, uint64_t hash, int mode) {
  size_t at = hash & (t->capacity - 1);
  for (;;) {
    FluaEntry *match = t->entries + at;
    if (!match->hash ||
        (match->hash == hash && match->length == n && (!n || flua_dict_equal(t->bytes + match->start, bytes, n, mode))))
      return match;
    at = (at + 1) & (t->capacity - 1);
  }
}

static void flua_dict_grow(FluaDict *t) {
  size_t old = t->capacity;
  if (old > ((size_t)-1) / sizeof(FluaEntry) / 2) flua_dict_failure();
  size_t count = old ? old * 2 : 16;
  FluaEntry *entries = flua_dict_memory(count * sizeof(FluaEntry));
  memset(entries, 0, count * sizeof(FluaEntry));
  for (size_t i = 0; i < old; i++) {
    FluaEntry e = t->entries[i];
    if (!e.hash) continue;
    size_t j = e.hash & (count - 1);
    while (entries[j].hash)
      j = (j + 1) & (count - 1);
    entries[j] = e;
  }
  flua_dict_free(t->entries, old * sizeof(FluaEntry));
  t->capacity = count;
  t->entries = entries;
}

long long flua_dict_next(const FluaDict *t, long long position) {
  for (size_t j = (size_t)position; j < t->capacity; ++j)
    if (t->entries[j].hash) return (long long)j + 1;
  return 0;
}
long long flua_dict_item(const FluaDict *t, long long position) {
  return t->entries[position - 1].value;
}
long long flua_dict_key_length(const FluaDict *t, long long position) {
  return (long long)t->entries[position - 1].length;
}

long long *flua_dict_lookup(FluaDict *t, const unsigned char *bytes, long long size, int mode, long long *snapshot) {
  if (!t->count) return NULL;
  size_t n = (size_t)size;
  FluaEntry *e = flua_dict_slot(t, bytes, n, flua_dict_hash(bytes, n, mode), mode);
  if (!e->hash) return NULL;
  *snapshot = e->value;
  return snapshot;
}

long long flua_dict_get(FluaDict *t, const unsigned char *bytes, long long size, int mode, long long fallback) {
  long long value;
  return flua_dict_lookup(t, bytes, size, mode, &value) ? value : fallback;
}
void flua_dict_print(const long long *value) {
  if (value) flua_write_int(*value);
  else fputs("nil", stdout);
}
const char *flua_dict_type(const long long *value) {
  return value ? "number" : "nil";
}
const char *flua_dict_math_type(const long long *value) {
  return value ? "integer" : NULL;
}
long long flua_dict_default(const long long *value, long long fallback) {
  return value ? *value : fallback;
}
int flua_dict_eq(const long long *left, const long long *right) {
  return left && right ? *left == *right : left == right;
}
int flua_dict_eq_int(const long long *left, long long right) {
  return left && *left == right;
}

void flua_dict_set(FluaDict *t, const unsigned char *bytes, long long size, int mode, long long value) {
  if (!t->capacity) flua_dict_grow(t);
  size_t n = (size_t)size;
  uint64_t hash = flua_dict_hash(bytes, n, mode);
  FluaEntry *e = flua_dict_slot(t, bytes, n, hash, mode);
  if (!e->hash) {
    if (t->count >= t->capacity - t->capacity / 4) {
      flua_dict_grow(t);
      e = flua_dict_slot(t, bytes, n, hash, mode);
    }
    if (n > (size_t)-1 - t->used) flua_dict_failure();
    if (n + t->used > t->space) {
      size_t cap = t->space ? t->space : 128;
      while (cap < n + t->used) {
        if (cap > (size_t)-1 / 2) flua_dict_failure();
        cap *= 2;
      }
      unsigned char *data = flua_dict_memory(cap);
      if (t->used) memcpy(data, t->bytes, t->used);
      flua_dict_free(t->bytes, t->space);
      t->space = cap;
      t->bytes = data;
    }
    e->hash = hash;
    e->start = t->used;
    e->length = n;
    if (n && !mode) memcpy(t->bytes + t->used, bytes, n);
    else
      for (size_t j = 0; j < n; ++j)
        t->bytes[t->used + j] = flua_dict_case(bytes[j], mode);
    t->used += n;
    t->count++;
  }
  e->value = value;
}
