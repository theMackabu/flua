#include <assert.h>
#include <float.h>
#include <limits.h>

#define FLUA_PROFILE 1
#define FLUA_PROFILE_KEY "native-helper-check"
#include "../runtime/output.c"
#include "../runtime/numbers.c"
#include "../runtime/utf8.c"
#include "../runtime/text.c"
#include "../runtime/lines.c"
#include "../runtime/dictionary.c"
#include "../runtime/arrays.c"

static void balanced(void) {
  assert(flua_allocations == flua_releases && flua_bytes == 0);
}

static void numeric(void) {
  long long value;
  double f;
  assert(flua_parse_input(0, NULL, 0, "-9223372036854775808", 0, &value) == 1);
  assert(value == LLONG_MIN);
  assert(flua_parse_input(0, NULL, 0, "9223372036854775808", 0, &f) == 2);
  assert(f == 0x1p63 && flua_compare_if(LLONG_MAX, f) < 0);
  assert(flua_compare_if(LLONG_MIN, -f) == 0 && flua_compare_if(1, NAN) == 2);
  assert(flua_parse_input(0, NULL, 0, "18446744073709551616", 10, &value) == 1 && !value);
  assert(flua_parse_input(0, NULL, 0, "0xFFFFFFFFFFFFFFFF", 0, &value) == 1 && value == -1);
  assert(flua_parse_input(0, NULL, 0, "1.25", 1, &value) == 0);
  assert(flua_parse_input(0, NULL, 0, "nan", 0, &value) == 0);
  assert(flua_str_radix((const unsigned char *)"Zzz", 3, 36) == 46655);
  char range[] = {' ', '-', '4', '2', '\t', '7'};
  assert(flua_str_integer(range, 5, 10, &value) && value == -42);
  assert(!flua_str_integer(range, 6, 10, &value));
  assert(!flua_str_integer("3\0", 2, 0, &value));
  char big[130];
  memset(big, '0', sizeof big);
  assert(flua_str_integer(big, sizeof big, 0, &value) && value == 0);
  assert(!flua_str_integer(NULL, -1, 0, &value));
  assert(flua_forlimit(INFINITY, 1) == LLONG_MAX);
  assert(flua_forlimit(-INFINITY, 0) == LLONG_MIN);
  assert(flua_forlimit(-0.25, 1) == -1 && flua_forlimit(-0.25, 0) == 0);
  long long *a = flua_array_new(3, sizeof(*a));
  a[0] = LLONG_MIN;
  a[1] = 0;
  a[2] = LLONG_MAX;
  char *s = flua_str_join_ints(a, 3, "\0", 1);
  assert(flua_str_length(s) == flua_str_join_ints_len(a, 3, 1));
  assert(!memcmp(s, "-9223372036854775808\0000\0009223372036854775807", 42));
  flua_str_drop(s);
  flua_array_drop(a);
  assert(flua_array_new(0, 8) == NULL);
  flua_array_drop(NULL);
  s = flua_str_fmt_float("%.99f", -DBL_MAX);
  assert(flua_str_length(s) == flua_str_fmt_float_len("%.99f", -DBL_MAX));
  flua_str_drop(s);
  balanced();
}

static void text(void) {
  unsigned char data[256];
  for (int i = 0; i < 256; i++)
    data[i] = (unsigned char)i;
  const char *bytes = (const char *)data;
  long long digit;
  assert(flua_str_byte(data, 256, -1, &digit) && digit == 255);
  assert(flua_str_byte(data, 256, 1, &digit) && digit == 0);
  assert(!flua_str_byte(data, 256, LLONG_MIN, &digit));
  assert(!flua_str_byte(data, 256, 0, &digit));
  char *quoted = flua_str_quote(bytes, 256);
  assert(flua_str_length(quoted) == flua_str_quote_len(bytes, 256));
  flua_str_drop(quoted);
  const long long offsets[] = {LLONG_MIN, -257, -256, -2, -1, 0, 1, 2, 255, 256, 257, LLONG_MAX};
  for (size_t i = 0; i < sizeof offsets / sizeof *offsets; i++) {
    long long a = offsets[i];
    for (size_t j = 0; j < sizeof offsets / sizeof *offsets; j++) {
      long long b = offsets[j];
      char *s = flua_str_slice(bytes, 256, a, b);
      long long n = flua_str_slicelen(256, a, b);
      assert(flua_str_length(s) == n && n >= 0 && n <= 256);
      if (n) assert(!memcmp(s, bytes + flua_str_start(a, 256), n));
      flua_str_drop(s);
    }
  }
  for (int width = 0; width <= 4; ++width)
    for (int sep = 0; sep <= 3; ++sep)
      for (int count = -1; count <= 128; count++) {
        char *s = flua_str_repeat(bytes, width, count, "abc", sep);
        long long n = flua_str_repeatlen(width, count, sep);
        assert(flua_str_length(s) == n && s[n] == 0);
        for (int i = 0; i < n; i++) {
          int j = i % (width + sep);
          assert(s[i] == (j < width ? bytes[j] : "abc"[j - width]));
        }
        flua_str_drop(s);
      }
  assert(flua_str_find(bytes, 256, bytes + 254, 2, 0) == 254);
  assert(flua_str_find(bytes, 256, "", 0, 256) == 256);
  assert(flua_str_find(bytes, 256, "", 0, LLONG_MAX) == -1);
  assert(flua_str_compare(NULL, -1, "", 0) < 0);
  assert(flua_str_compare(NULL, -1, NULL, -1) == 0);
  balanced();
}

static void unicode(void) {
  const unsigned char s[] = {0, 0xc2, 0xa2, 0xe2, 0x82, 0xac, 0xf4, 0x8f, 0xbf, 0xbf};
  const unsigned code[] = {0, 162, 8364, 0x10ffff};
  long long at = 0;
  for (unsigned i = 0; i < 4; ++i) {
    for (unsigned j = 0; j <= i; ++j)
      assert(!flua_utf8_next(s, at + j, at));
    unsigned long long pair = flua_utf8_next(s, sizeof s, at);
    assert((unsigned)pair == code[i] && pair >> 32 == i + 1);
    at += i + 1;
  }
  assert(!flua_utf8_next(s, sizeof s, at));
  assert(flua_utf8_length(s, sizeof s) == 4);
  assert(!flua_utf8_valid((const unsigned char *)"\xed\xa0\x80"));
  assert(!flua_utf8_valid((const unsigned char *)"x\x80"));
  assert(!flua_utf8_valid((const unsigned char *)"\xf4\x90\x80\x80"));
}

static void dictionary(void) {
  FluaDict *dict = flua_dict_new();
  const unsigned char empty[] = "";
  long long stash;
  assert(!flua_dict_lookup(dict, empty, 0, 0, &stash));
  flua_dict_set(dict, empty, 0, 0, 0);
  long long *previous = flua_dict_lookup(dict, empty, 0, 0, &stash);
  assert(flua_dict_default(previous, -1) == 0);
  for (int i = 1; i <= 8192; i++) {
    unsigned char key[] = {'A', 0, (unsigned char)(i >> 8), (unsigned char)i};
    flua_dict_set(dict, key, sizeof key, 0, i);
    key[0] = 'a';
    assert(flua_dict_get(dict, key, sizeof key, 0, -1) == -1);
  }
  flua_dict_set(dict, empty, 0, 0, 1);
  assert(flua_dict_eq_int(previous, 0) && flua_dict_get(dict, empty, 0, 0, 0) == 1);
  long long sum = 0, n = 0;
  for (long long i = flua_dict_next(dict, 0); i; i = flua_dict_next(dict, i)) {
    n += flua_dict_key_length(dict, i);
    sum += flua_dict_item(dict, i);
  }
  assert(sum == 1 + 8192 * 8193 / 2 && n == 4 * 8192);
  flua_dict_set(dict, (const unsigned char *)"A\0b", 3, 2, 73);
  assert(flua_dict_get(dict, (const unsigned char *)"a\0B", 3, 2, 0) == 73);
  flua_dict_drop(dict);
  balanced();
}

static void arrays(void) {
  FluaVector *v = flua_vector_new();
  assert(!flua_vector_take(v));
  balanced();
  flua_peak = 0;
  v = flua_vector_new();
  FluaVector *b = flua_vector_new();
  FluaVector *f = flua_vector_new();
  for (int j = 0; j < 130000; j++) {
    assert(flua_vector_size(v) == j);
    flua_vector_int(v, j);
    flua_vector_bool(b, j & 1);
    flua_vector_float(f, j * 0.5);
  }
  assert(flua_peak == 3 * sizeof(FluaVector) + 131072 * (8 + 1 + 8));
  long long *data = flua_vector_take(v);
  unsigned char *flags = flua_vector_take(b);
  double *floats = flua_vector_take(f);
  for (int j = 0; j < 130000; j++)
    assert(data[j] == j && flags[j] == (j & 1) && floats[j] == j * 0.5);
  flua_array_drop(data);
  flua_array_drop(flags);
  flua_array_drop(floats);
  balanced();
  flua_array_move(NULL, NULL, 1, 0, 1, 8);
  flua_array_sort(NULL, 0, 0);
  long long items[1043], copy[1043];
  for (int count = 1; count <= 1043; count++) {
    for (int i = 0; i < count; i++)
      items[i] = (i * 17 + 3) % 13;
    if (count >= 2) {
      items[0] = LLONG_MAX;
      items[1] = LLONG_MIN;
    }
    flua_array_move(items, copy, 1, count, 1, 8);
    flua_array_sort(items, count, 0);
    flua_array_sort(copy, count, 1);
    for (int i = 0; i < count; i++) {
      assert(items[i] == copy[count - i - 1]);
      if (i) assert(items[i - 1] <= items[i]);
    }
    if (count >= 2) {
      flua_array_move(items, items, 1, count - 1, 2, 8);
      assert(items[1] == LLONG_MIN);
    }
  }
  balanced();
}

static int compare_integers(const void *x, const void *y) {
  long long a = *(const long long *)x, b = *(const long long *)y;
  return (a > b) - (a < b);
}

static void large_sorts(void) {
  long long data[4099], sorted[4099];
  unsigned long long seed = 42;
  for (int width = 1; width <= 8; ++width) {
    unsigned long long mask = ~0ULL >> (64 - 8 * width);
    for (int i = 0; i < 4099; ++i) {
      seed = seed * 6364136223846793005ULL + 1;
      data[i] = (long long)((seed & mask) - (mask >> 1));
    }
    data[0] = (long long)(mask - (mask >> 1));
    data[1] = -(long long)(mask >> 1);
    if (width == 8) {
      data[0] = LLONG_MAX;
      data[1] = LLONG_MIN;
    }
    memcpy(sorted, data, sizeof data);
    qsort(sorted, 4099, sizeof *sorted, compare_integers);
    flua_array_sort(data, 4099, 0);
    assert(!memcmp(data, sorted, sizeof data));
    flua_array_sort(data, 4099, 1);
    for (int i = 0; i < 4099; ++i)
      assert(data[i] == sorted[4098 - i]);
  }
  balanced();
}

static void lines(const char *file) {
  assert(freopen(file, "w+b", stdin));
  fputs("\n", stdin);
  for (int i = 0; i < 100000; i++)
    fputc(i % 7, stdin);
  fputs("\nlast", stdin);
  for (int keep = 0; keep < 2; keep++) {
    rewind(stdin);
    FluaLines *reader = flua_lines_open(keep);
    assert(flua_lines_next(reader) == keep);
    assert(flua_lines_next(reader) == 100000 + keep);
    assert(flua_lines_data(reader)[99999] == 99999 % 7);
    assert(flua_lines_next(reader) == 4 && !memcmp(flua_lines_data(reader), "last", 4));
    assert(flua_lines_next(reader) < 0);
    flua_lines_close(reader);
    balanced();
  }
}

int main(int argc, char **argv) {
  assert(argc == 2);
  large_sorts();
  numeric();
  text();
  unicode();
  dictionary();
  arrays();
  lines(argv[1]);
  puts("Native helpers passed");
}
