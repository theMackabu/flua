typedef struct {
  char *data;
  size_t capacity;
  int keep;
} FluaLines;

FluaLines *flua_lines_open(int keep) {
  FluaLines *lines = malloc(sizeof(FluaLines));
  if (!lines) flua_string_failure();
  lines->capacity = 256;
  lines->data = malloc(lines->capacity);
  if (!lines->data) flua_string_failure();
  lines->keep = keep;
#ifdef FLUA_PROFILE
  flua_allocated(sizeof(FluaLines));
  flua_allocated(lines->capacity);
#endif
  return lines;
}

void flua_lines_close(FluaLines *lines) {
#ifdef FLUA_PROFILE
  flua_released(lines->capacity);
  flua_released(sizeof(FluaLines));
#endif
  free(lines->data);
  free(lines);
}

const char *flua_lines_data(FluaLines *lines) {
  return lines->data;
}

long long flua_lines_next(FluaLines *lines) {
  size_t n = 0;
  for (;;) {
    int c = fgetc(stdin);
    if (c == EOF) {
      if (ferror(stdin)) {
        fputs("flua: error reading standard input\n", stderr);
        exit(1);
      }
      if (!n) return -1;
      break;
    }
    if (c == '\n' && !lines->keep) break;
    if (n == lines->capacity) {
      if (n > ((size_t)-1) / 2 || n > 0x3fffffffffffffffULL) flua_string_failure();
      size_t capacity = n * 2;
      char *data = malloc(capacity);
      if (!data) flua_string_failure();
      memcpy(data, lines->data, n);
#ifdef FLUA_PROFILE
      flua_allocated(capacity);
      flua_released(lines->capacity);
#endif
      free(lines->data);
      lines->data = data;
      lines->capacity = capacity;
    }
    lines->data[n++] = (char)c;
    if (c == '\n') break;
  }
  return (long long)n;
}
