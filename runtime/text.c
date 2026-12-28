#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long long flua_scan(const unsigned char *subject, long long length, const unsigned char *mask, long long offset,
                    int consume) {
  while (offset < length && mask[subject[offset]] == consume)
    ++offset;
  return offset;
}

long long flua_str_radix(const unsigned char *text, long long n, long long base) {
  unsigned long long result = 0;
  for (long long i = 0; i < n; ++i) {
    unsigned c = text[i];
    unsigned digit = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
    result = result * (unsigned long long)base + digit;
  }
  return (long long)result;
}
int flua_str_short_digits(const unsigned char *s) {
  int run = 0;
  while (*s) {
    if (*s >= '0' && *s <= '9') {
      if (++run > 18) return 0;
    } else run = 0;
    ++s;
  }
  return 1;
}

static void flua_string_failure(void) {
  fputs("flua: string allocation failed\n", stderr);
  exit(1);
}
static char *flua_string_allocate(unsigned long long count) {
  if (count > (size_t)-1 - sizeof(long long) - 1 || count > 0x7fffffffffffffffULL) flua_string_failure();
  long long *header = malloc(sizeof(long long) + (size_t)count + 1);
  if (!header) flua_string_failure();
  *header = (long long)count;
#ifdef FLUA_PROFILE
  flua_allocated(count);
#endif
  char *text = (char *)(header + 1);
  text[count] = 0;
  return text;
}
long long flua_str_length(const char *text) {
  return ((const long long *)text)[-1];
}
char *flua_str_space(long long n) {
  return flua_string_allocate(n);
}
long long flua_str_append(char *dest, long long at, const char *p, long long n) {
  if (n < 0 || n > 0x7fffffffffffffffLL - at) flua_string_failure();
  if (dest && n) memcpy(dest + at, p, (size_t)n);
  return at + n;
}
long long flua_str_position(char *dest, long long at, long long pos) {
  char digits[24];
  int n = snprintf(digits, sizeof digits, "%lld", pos);
  if (n <= 0 || n >= (int)sizeof digits) flua_string_failure();
  return flua_str_append(dest, at, digits, n);
}
void flua_str_drop(char *text) {
  if (!text) return;
#ifdef FLUA_PROFILE
  flua_released(flua_str_length(text));
#endif
  free((long long *)text - 1);
}
long long *flua_str_integer(const char *text, long long n, long long base, long long *slot) {
  if (n <= 0) return NULL;
  if (base) return flua_input_radix(text, (size_t)n, (unsigned)base, slot) ? slot : NULL;
  if (memchr(text, 0, (size_t)n)) return NULL;
  char local[128];
  char *s = n < (long long)sizeof(local) ? local : flua_string_allocate(n);
  memcpy(s, text, (size_t)n);
  s[n] = 0;
  int ok = flua_parse_input(0, NULL, 0, s, 1, slot);
  if (s != local) flua_str_drop(s);
  return ok ? slot : NULL;
}
long long *flua_str_byte(const unsigned char *text, long long n, long long index, long long *slot) {
  if (!index || index < -n || index > n) return NULL;
  *slot = text[index < 0 ? n + index : index - 1];
  return slot;
}
void flua_str_write(const char *text) {
  fwrite(text, 1, (size_t)flua_str_length(text), stdout);
}
long long flua_str_start(long long init, long long length) {
  if (init > 0) return init - 1;
  if (!init || init < -length) return 0;
  return length + init;
}
long long flua_str_find(const char *text, long long n, const char *needle, long long m, long long at) {
  if (at > n || m > n - at) return -1;
  if (!m) return at;
  while (at <= n - m) {
    const char *p = memchr(text + at, (unsigned char)needle[0], (size_t)(n - m - at + 1));
    if (!p) break;
    if (m == 1 || !memcmp(p + 1, needle + 1, (size_t)(m - 1))) return p - text;
    at = p - text + 1;
  }
  return -1;
}
char *flua_str_concat(const char *a, long long n, const char *b, long long m) {
  char *out = flua_string_allocate((unsigned long long)n + (unsigned long long)m);
  if (n) memcpy(out, a, (size_t)n);
  if (m) memcpy(out + n, b, (size_t)m);
  return out;
}

char *flua_str_transform(const char *a, long long n, int mode) {
  char *out = flua_string_allocate(n);
  for (long long j = 0; j < n; j++) {
    unsigned char c = (unsigned char)a[j];
    out[j] = mode == 0 ? a[n - 1 - j] : mode == 1 ? (char)toupper(c) : (char)tolower(c);
  }
  return out;
}

char *flua_str_slice(const char *a, long long n, long long first, long long last) {
  if (first < 0) first = n + first + 1;
  if (last < 0) last = n + last + 1;
  if (first < 1) first = 1;
  if (last > n) last = n;
  if (last < first) return flua_string_allocate(0);
  long long count = last - first + 1;
  char *out = flua_string_allocate(count);
  memcpy(out, a + (first - 1), (size_t)count);
  return out;
}

char *flua_str_repeat(const char *a, long long n, long long count, const char *sep, long long m) {
  if (count <= 0 || (!n && !m)) return flua_string_allocate(0);
  unsigned long long cap = (size_t)-1 - sizeof(long long) - 1;
  if ((unsigned long long)n > cap / (unsigned long long)count) flua_string_failure();
  unsigned long long len = (unsigned long long)count * (unsigned long long)n;
  if (count > 1 && (unsigned long long)m > (cap - len) / (unsigned long long)(count - 1)) flua_string_failure();
  len += (unsigned long long)(count - 1) * (unsigned long long)m;
  char *out = flua_string_allocate(len);
  if (!len) return out;
  if (n == 1 && m == 0) {
    memset(out, (unsigned char)*a, (size_t)len);
    return out;
  }
  size_t filled = (size_t)n;
  if (n) memcpy(out, a, filled);
  if (count > 1 && m) {
    memcpy(out + filled, sep, (size_t)m);
    filled += (size_t)m;
  }
  while (filled < len) {
    size_t next = (size_t)len - filled;
    if (next > filled) next = filled;
    memcpy(out + filled, out, next);
    filled += next;
  }
  return out;
}

char *flua_str_int(long long n) {
  char digits[32];
  int len = snprintf(digits, sizeof digits, "%lld", n);
  char *out = flua_string_allocate(len);
  memcpy(out, digits, (size_t)len);
  return out;
}
char *flua_str_float(double n) {
  char digits[64];
  int len = flua_format_double(digits, n);
  char *out = flua_string_allocate(len);
  memcpy(out, digits, (size_t)len);
  return out;
}
long long flua_str_compare(const char *a, long long n, const char *b, long long m) {
  if (n < 0 || m < 0) return n == m ? 0 : n < m ? -1 : 1;
  size_t extent = (size_t)(n < m ? n : m);
  int cmp = extent ? memcmp(a, b, extent) : 0;
  return cmp ? cmp : (n < m ? -1 : n > m);
}

long long flua_str_intlen(long long n) {
  char digits[32];
  return snprintf(digits, sizeof digits, "%lld", n);
}
long long flua_str_floatlen(double n) {
  char digits[64];
  return flua_format_double(digits, n);
}
long long flua_str_slicelen(long long n, long long first, long long last) {
  if (first < 0) first = n + first + 1;
  if (last < 0) last = n + last + 1;
  if (first < 1) first = 1;
  if (last > n) last = n;
  return last < first ? 0 : last - first + 1;
}
long long flua_str_repeatlen(long long n, long long count, long long m) {
  if (count <= 0) return 0;
  unsigned long long cap = (size_t)-1 - sizeof(long long) - 1;
  if (cap > 0x7fffffffffffffffULL) cap = 0x7fffffffffffffffULL;
  if ((unsigned long long)n > cap / (unsigned long long)count) flua_string_failure();
  unsigned long long len = (unsigned long long)count * (unsigned long long)n;
  if (count > 1 && (unsigned long long)m > (cap - len) / (unsigned long long)(count - 1)) flua_string_failure();
  return (long long)(len + (unsigned long long)(count - 1) * (unsigned long long)m);
}
long long flua_str_joinlen(long long a, long long b) {
  unsigned long long n = (unsigned long long)a + (unsigned long long)b;
  if (n > (size_t)-1 - sizeof(long long) - 1 || n > 0x7fffffffffffffffULL) flua_string_failure();
  return (long long)n;
}

enum { FLUA_FMT_CAP = 512 };
static int flua_format_int(char *buf, const char *fmt, long long x) {
  char suffix = fmt[strlen(fmt) - 1];
  if (suffix == 'c') return snprintf(buf, FLUA_FMT_CAP, fmt, (int)x);
  if (suffix == 'i' || suffix == 'd') return snprintf(buf, FLUA_FMT_CAP, fmt, x);
  return snprintf(buf, FLUA_FMT_CAP, fmt, (unsigned long long)x);
}
static int flua_format_float(char *buf, const char *fmt, double x) {
  return snprintf(buf, FLUA_FMT_CAP, fmt, x);
}
static char *flua_formatted(const char *buf, long long len) {
  if (len < 0 || len >= FLUA_FMT_CAP) flua_string_failure();
  char *out = flua_string_allocate(len);
  if (len) memcpy(out, buf, (size_t)len);
  return out;
}
char *flua_str_fmt_int(const char *fmt, long long x) {
  char buf[FLUA_FMT_CAP];
  int len = flua_format_int(buf, fmt, x);
  return flua_formatted(buf, len);
}
long long flua_str_fmt_int_len(const char *fmt, long long x) {
  char buf[FLUA_FMT_CAP];
  return flua_format_int(buf, fmt, x);
}
char *flua_str_fmt_float(const char *fmt, double x) {
  char buf[FLUA_FMT_CAP];
  int len = flua_format_float(buf, fmt, x);
  return flua_formatted(buf, len);
}
long long flua_str_fmt_float_len(const char *fmt, double x) {
  char buf[FLUA_FMT_CAP];
  return flua_format_float(buf, fmt, x);
}
char *flua_str_fmt_text(const char *fmt, const char *x) {
  size_t len = strlen(x);
  if (len >= 100 && !strchr(fmt, '.')) {
    char *out = flua_string_allocate(len);
    memcpy(out, x, len);
    return out;
  }
  char buf[FLUA_FMT_CAP];
  int n = snprintf(buf, FLUA_FMT_CAP, fmt, x);
  return flua_formatted(buf, n);
}
long long flua_str_fmt_text_len(const char *fmt, const char *x) {
  size_t len = strlen(x);
  if (len >= 100 && !strchr(fmt, '.')) return (long long)len;
  char buf[FLUA_FMT_CAP];
  return snprintf(buf, FLUA_FMT_CAP, fmt, x);
}

static int flua_quoted_byte(char *dst, unsigned char c, int digit) {
  if (c == '"' || c == '\\' || c == '\n') {
    if (dst) {
      dst[0] = '\\';
      dst[1] = (char)c;
    }
    return 2;
  }
  if (iscntrl(c)) {
    int digits = digit || c >= 100 ? 3 : c >= 10 ? 2 : 1;
    if (dst) {
      dst[0] = '\\';
      for (int i = digits; i > 0; i--) {
        dst[i] = (char)('0' + c % 10);
        c /= 10;
      }
    }
    return 1 + digits;
  }
  if (dst) dst[0] = (char)c;
  return 1;
}
long long flua_str_quote_len(const char *a, long long n) {
  unsigned long long len = 2;
  for (long long i = 0; i < n; i++)
    len += flua_quoted_byte(NULL, (unsigned char)a[i], i + 1 < n && isdigit((unsigned char)a[i + 1]));
  if (len > 0x7fffffffffffffffULL) flua_string_failure();
  return (long long)len;
}
char *flua_str_quote(const char *a, long long n) {
  char *out = flua_string_allocate(flua_str_quote_len(a, n));
  char *p = out;
  *p++ = '"';
  for (long long i = 0; i < n; i++)
    p += flua_quoted_byte(p, (unsigned char)a[i], i + 1 < n && isdigit((unsigned char)a[i + 1]));
  *p = '"';
  return out;
}

static void flua_format_write(const char *buf, int len) {
  if (len < 0 || len >= FLUA_FMT_CAP) flua_string_failure();
  if (len) fwrite(buf, 1, (size_t)len, stdout);
}
void flua_str_fmt_int_write(const char *fmt, long long x) {
  char buf[FLUA_FMT_CAP];
  int len = flua_format_int(buf, fmt, x);
  flua_format_write(buf, len);
}
void flua_str_fmt_float_write(const char *fmt, double x) {
  char buf[FLUA_FMT_CAP];
  int len = flua_format_float(buf, fmt, x);
  flua_format_write(buf, len);
}
void flua_str_fmt_text_write(const char *fmt, const char *x) {
  size_t len = strlen(x);
  if (len >= 100 && !strchr(fmt, '.')) {
    fwrite(x, 1, len, stdout);
    return;
  }
  char buf[FLUA_FMT_CAP];
  int n = snprintf(buf, FLUA_FMT_CAP, fmt, x);
  flua_format_write(buf, n);
}

static int flua_array_digits(char *buf, const void *values, long long i, int floating) {
  if (floating) return flua_format_double(buf, ((const double *)values)[i]);
  return snprintf(buf, 64, "%lld", ((const long long *)values)[i]);
}
static long long flua_array_measure(const void *values, long long count, long long sep, int floating) {
  char buf[64];
  long long length = flua_str_repeatlen(0, count, sep);
  for (long long j = 0; j < count; j++)
    length = flua_str_joinlen(length, flua_array_digits(buf, values, j, floating));
  return length;
}
static char *flua_array_join(const void *values, long long count, const char *sep, long long n, int floating) {
  char *out = flua_string_allocate(flua_array_measure(values, count, n, floating));
  char *p = out;
  char buf[64];
  for (long long j = 0; j < count; j++) {
    if (j && n) {
      memcpy(p, sep, (size_t)n);
      p += n;
    }
    int len = flua_array_digits(buf, values, j, floating);
    memcpy(p, buf, (size_t)len);
    p += len;
  }
  return out;
}
long long flua_str_join_ints_len(const void *values, long long count, long long n) {
  return flua_array_measure(values, count, n, 0);
}
long long flua_str_join_floats_len(const void *values, long long count, long long n) {
  return flua_array_measure(values, count, n, 1);
}
char *flua_str_join_ints(const void *values, long long count, const char *sep, long long n) {
  return flua_array_join(values, count, sep, n, 0);
}
char *flua_str_join_floats(const void *values, long long count, const char *sep, long long n) {
  return flua_array_join(values, count, sep, n, 1);
}

void flua_str_write_view(const char *ptr, long long size) {
  if (ptr) fwrite(ptr, 1, (size_t)size, stdout);
  else fputs("nil", stdout);
}
