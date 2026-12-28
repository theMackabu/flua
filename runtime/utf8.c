#include <string.h>
unsigned long long flua_utf8_next(const unsigned char *text, long long len, long long at) {
  if ((unsigned long long)at >= (unsigned long long)len) return 0;
  const unsigned char *p = text + at;
  int bytes = 1;
  unsigned code = p[0];
  if (code >= 128) {
    if (code < 194 || code > 244) return 0;
    bytes = code < 224 ? 2 : code < 240 ? 3 : 4;
    if (len - at < bytes) return 0;
    code &= 127u >> bytes;
    for (int j = 1; j < bytes; j++) {
      if ((p[j] & 192) != 128) return 0;
      code = (code << 6) | (p[j] & 63);
    }
    if ((bytes == 3 && code < 2048) || (bytes == 4 && code < 65536) || code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff))
      return 0;
  }
  if (len - at > bytes && (p[bytes] & 192) == 128) return 0;
  return ((unsigned long long)bytes << 32) | code;
}
int flua_utf8_valid(const unsigned char *text) {
  long long n = (long long)strlen((const char *)text);
  for (long long i = 0; i < n;) {
    unsigned long long pair = flua_utf8_next(text, n, i);
    if (!pair) return 0;
    i += (long long)(pair >> 32);
  }
  return 1;
}
long long flua_utf8_length(const unsigned char *text, long long n) {
  long long count = 0;
  for (long long i = 0; i < n; i++)
    count += (text[i] & 192) != 128;
  return count;
}
