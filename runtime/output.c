#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef FLUA_PROFILE
static unsigned long long flua_allocations, flua_releases, flua_bytes, flua_peak;
static void flua_allocated(unsigned long long bytes) {
  flua_allocations++;
  flua_bytes += bytes;
  if (flua_bytes > flua_peak) flua_peak = flua_bytes;
}
static void flua_released(unsigned long long bytes) {
  flua_releases++;
  flua_bytes -= bytes;
}
#endif

void flua_write_int(long long value) {
  char buf[21];
  char *end = buf + sizeof buf;
  char *p = end;
  unsigned long long magnitude = (unsigned long long)value;
  if (value < 0) magnitude = 0ULL - magnitude;
  do {
    *--p = (char)('0' + magnitude % 10);
    magnitude /= 10;
  } while (magnitude);
  if (value < 0) *--p = '-';
  fwrite(p, 1, end - p, stdout);
}

static int flua_format_double(char *buf, double value) {
  int n = snprintf(buf, 64, "%.15g", value);
  if (strtod(buf, NULL) != value) n = snprintf(buf, 64, "%.17g", value);
  if (buf[strspn(buf, "-0123456789")] == 0) {
    buf[n++] = '.';
    buf[n++] = '0';
  }
  return n;
}
void flua_write_float(double value) {
  char buf[64];
  int n = flua_format_double(buf, value);
  fwrite(buf, 1, n, stdout);
}

void flua_write_bytes(const char *bytes, long long size) {
  fwrite(bytes, 1, size, stdout);
}
void flua_write_tab(void) {
  putchar('\t');
}
void flua_write_line(void) {
  putchar('\n');
  fflush(stdout);
}

const char *flua_argument(int argc, char **argv, long long i) {
  return i >= 0 && i < argc ? argv[i] : NULL;
}
const char *flua_matching_argument(const char *arg, const char *expected) {
  return arg && !strcmp(arg, expected) ? arg : NULL;
}
long long flua_nargs(int argc) {
  return argc > 0 ? argc - 1 : 0;
}
const char *flua_argtype(const char *arg) {
  return arg ? "string" : "nil";
}
void flua_write_argument(const char *arg) {
  fputs(arg ? arg : "nil", stdout);
}
void flua_write_rest(int argc, char **argv, int tab) {
  for (int i = 1; i < argc; i++) {
    if (tab || i > 1) putchar('\t');
    fputs(argv[i], stdout);
  }
}

static void *flua_array_resize(void *data, long long count, int width) {
  size_t extra = 0;
#ifdef FLUA_PROFILE
  extra = sizeof(unsigned long long);
  unsigned long long previous = 0;
  if (data) {
    data = (unsigned long long *)data - 1;
    previous = *(unsigned long long *)data;
  }
#endif
  void *memory = NULL;
  if ((unsigned long long)count <= ((size_t)-1 - extra) / width) {
    size_t size = (size_t)count * width + extra;
    memory = data ? realloc(data, size) : malloc(size);
  }
  if (!memory) {
    fputs("flua: cannot allocate numeric sequence\n", stderr);
    exit(1);
  }
#ifdef FLUA_PROFILE
  if (previous) flua_released(previous);
  unsigned long long *base = memory;
  *base = (unsigned long long)count * width;
  flua_allocated(*base);
  memory = base + 1;
#endif
  return memory;
}
void *flua_array_new(long long count, int width) {
  return count > 0 ? flua_array_resize(NULL, count, width) : NULL;
}
void flua_array_drop(void *memory) {
  if (!memory) return;
#ifdef FLUA_PROFILE
  unsigned long long *base = (unsigned long long *)memory - 1;
  flua_released(*base);
  memory = base;
#endif
  free(memory);
}

static int input_integer(const char *s, unsigned long long *bits) {
  const char *spaces = " \t\n\r\f\v";
  s += strspn(s, spaces);
  int neg = *s == '-';
  if (neg || *s == '+') s++;
  unsigned long long n = 0;
  int hex = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
  if (hex) s += 2;
  const char *first = s;
  for (;; s++) {
    int d;
    if (*s >= '0' && *s <= '9') d = *s - '0';
    else if (hex && *s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
    else if (hex && *s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
    else break;
    if (!hex && (n > 922337203685477580ULL || (n == 922337203685477580ULL && d > 7 + neg))) return 0;
    n = n * (hex ? 16 : 10) + d;
  }
  if (s == first || s[strspn(s, spaces)]) return 0;
  *bits = neg ? 0ULL - n : n;
  return 1;
}

static int flua_number_space(char c) {
  return c == ' ' || (c >= '\t' && c <= '\r');
}
static int flua_input_radix(const char *s, size_t length, unsigned base, void *slot) {
  const char *end = s + length;
  while (s < end && flua_number_space(*s))
    ++s;
  int neg = s < end && *s == '-';
  if (s < end && (neg || *s == '+')) ++s;
  const char *first = s;
  unsigned long long n = 0;
  for (; s < end; s++) {
    unsigned d;
    if (*s >= '0' && *s <= '9') d = *s - '0';
    else if (*s >= 'a' && *s <= 'z') d = *s - 'a' + 10;
    else if (*s >= 'A' && *s <= 'Z') d = *s - 'A' + 10;
    else break;
    if (d >= base) return 0;
    n = n * base + d;
  }
  if (s == first) return 0;
  while (s < end && flua_number_space(*s))
    ++s;
  if (s != end) return 0;
  if (neg) n = 0ULL - n;
  memcpy(slot, &n, 8);
  return 1;
}

int flua_parse_input(int argc, char **argv, long long index, const char *fallback, int conversion, void *slot) {
  const char *s = flua_argument(argc, argv, index);
  if (!s) s = fallback;
  if (!s) return 0;
  if (conversion > 1) return flua_input_radix(s, strlen(s), (unsigned)conversion, slot);
  unsigned long long n;
  if (input_integer(s, &n)) {
    memcpy(slot, &n, 8);
    return 1;
  }
  if (strpbrk(s, "nN")) return 0;
  char *end;
  double x = strtod(s, &end);
  if (end == s || end[strspn(end, " \t\n\r\f\v")]) return 0;
  if (conversion == 1) {
    if (!(x >= -0x1p63 && x < 0x1p63)) return 0;
    long long i = (long long)x;
    if ((double)i != x) return 0;
    memcpy(slot, &i, 8);
    return 1;
  }
  memcpy(slot, &x, 8);
  return 2;
}

#ifdef FLUA_PROFILE
void flua_profile_direct(int version) {
  fprintf(stderr,
          "{\"event\":\"flua-profile\",\"key\":\"%s\",\"mode\":\"direct\",\"path\":%d,"
          "\"interpreter_transfers\":0,\"functions\":[],\"buffers\":{\"allocated\":%llu,"
          "\"released\":%llu,\"live_bytes\":%llu,\"peak_bytes\":%llu}}\n",
          FLUA_PROFILE_KEY, version, flua_allocations, flua_releases, flua_bytes, flua_peak);
}
#endif

long long flua_text_len(const char *text) {
  return (long long)strlen(text);
}

const char *flua_bool_text(int value) {
  return value ? "true" : "false";
}
void flua_write_bool(int value) {
  fputs(flua_bool_text(value), stdout);
}
long long flua_optional_len(const char *s) {
  return s ? (long long)strlen(s) : -1;
}

void flua_write_flush(void) {
  fflush(stdout);
}
