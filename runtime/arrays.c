typedef struct {
  void *data;
  long long size, capacity;
} FluaVector;

FluaVector *flua_vector_new(void) {
  FluaVector *v = flua_array_new(1, sizeof(*v));
  *v = (FluaVector){0};
  return v;
}
long long flua_vector_size(const FluaVector *v) {
  return v->size;
}
static void flua_vector_reserve(FluaVector *v, int width) {
  if (v->size < v->capacity) return;
  if (v->capacity > 0x3fffffffffffffffLL) {
    fputs("flua: sequence too large\n", stderr);
    exit(1);
  }
  long long capacity = v->capacity ? v->capacity * 2 : 16;
  v->data = flua_array_resize(v->data, capacity, width);
  v->capacity = capacity;
}
void flua_vector_int(FluaVector *v, long long value) {
  flua_vector_reserve(v, 8);
  ((long long *)v->data)[v->size++] = value;
}
void flua_vector_float(FluaVector *v, double value) {
  flua_vector_reserve(v, 8);
  ((double *)v->data)[v->size++] = value;
}
void flua_vector_bool(FluaVector *v, int value) {
  flua_vector_reserve(v, 1);
  ((unsigned char *)v->data)[v->size++] = (unsigned char)value;
}
void *flua_vector_take(FluaVector *v) {
  void *result = v->data;
  flua_array_drop(v);
  return result;
}

void flua_array_move(const void *src, void *dst, long long first, long long last, long long dest, int width) {
  if (last < first) return;
  memmove((char *)dst + (size_t)(dest - 1) * width, (const char *)src + (size_t)(first - 1) * width,
          (size_t)(last - first + 1) * width);
}

static int flua_ordered_before(long long a, long long b, int descending) {
  return descending ? a > b : a < b;
}

static unsigned long long flua_sort_key(long long value, long long first, int descending) {
  return descending ? (unsigned long long)first - value : (unsigned long long)value - first;
}

static void flua_radix_sort(long long *data, long long count, int descending) {
  long long lo = data[0], hi = lo;
  for (long long i = 1; i < count; ++i) {
    if (data[i] < lo) lo = data[i];
    if (data[i] > hi) hi = data[i];
  }
  long long first = descending ? hi : lo;
  unsigned long long span = (unsigned long long)hi - lo;
  long long *tmp = flua_array_new(count, sizeof(*data));
  long long *in = data, *out = tmp;
  for (int shift = 0; span; shift += 8, span >>= 8) {
    size_t pos[256] = {0};
    for (long long i = 0; i < count; ++i)
      ++pos[(flua_sort_key(in[i], first, descending) >> shift) & 255];
    size_t next = 0;
    for (int b = 0; b < 256; ++b) {
      size_t n = pos[b];
      pos[b] = next;
      next += n;
    }
    for (long long i = 0; i < count; ++i) {
      unsigned bucket = (flua_sort_key(in[i], first, descending) >> shift) & 255;
      out[pos[bucket]++] = in[i];
    }
    long long *swap = in;
    in = out;
    out = swap;
  }
  if (in != data) memcpy(data, in, (size_t)count * sizeof(*data));
  flua_array_drop(tmp);
}

void flua_array_sort(long long *data, long long count, int descending) {
  if (count < 2) return;
  long long i = 1;
  while (i < count && !flua_ordered_before(data[i], data[i - 1], descending))
    ++i;
  if (i == count) return;
  if (count >= 2048) {
    flua_radix_sort(data, count, descending);
    return;
  }
  enum { run = 16 };
  for (long long base = 0; base < count; base += run) {
    for (i = base + 1; i < base + run && i < count; i++) {
      long long v = data[i], j = i;
      while (j > base && flua_ordered_before(v, data[j - 1], descending)) {
        data[j] = data[j - 1];
        --j;
      }
      data[j] = v;
    }
  }
  if (count <= run) return;
  long long *tmp = flua_array_new(count, sizeof(*data));
  long long *in = data, *out = tmp;
  for (long long width = run; width < count; width *= 2) {
    for (long long low = 0; low < count; low += width * 2) {
      long long mid = low + width, high = mid + width;
      if (high > count) high = count;
      if (mid >= high || !flua_ordered_before(in[mid], in[mid - 1], descending)) {
        memcpy(out + low, in + low, (size_t)(high - low) * sizeof(*data));
        continue;
      }
      long long a = low, b = mid;
      for (i = low; i < high; i++) {
        int right = a == mid || (b < high && flua_ordered_before(in[b], in[a], descending));
        out[i] = right ? in[b++] : in[a++];
      }
    }
    long long *swap = in;
    in = out;
    out = swap;
  }
  if (in != data) memcpy(data, in, (size_t)count * sizeof(*data));
  flua_array_drop(tmp);
}
