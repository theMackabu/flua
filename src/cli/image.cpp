#include "cli/image.h"
#include "support/common.h"

namespace Flua {

bool FileLayout::fits(size_t at, size_t n) const {
  return at <= data.size() && n <= data.size() - at;
}

u64 FileLayout::read(size_t at, size_t width) {
  if (!fits(at, width)) {
    ok = false;
    return 0;
  }
  u64 n = 0;
  for (size_t j = 0; j < width; j++)
    n |= u64((unsigned char)data[at + j]) << (8 * j);
  return n;
}

String FileLayout::label(size_t at, size_t size) {
  if (!fits(at, size)) {
    ok = false;
    return {};
  }
  String name;
  for (size_t j = 0; j < size && data[at + j]; j++)
    name += data[at + j];
  return name;
}

void FileLayout::add(String name, size_t offset, size_t length, size_t gap) {
  if (!length) return;
  if (!fits(offset, length) || offset < cursor || gap > length) {
    ok = false;
    return;
  }
  if (offset > cursor) parts.push_back({"Headers and gaps", offset - cursor, 0});
  parts.push_back({std::move(name), length, gap});
  cursor = offset + length;
}

void FileLayout::macho() {
  size_t count = read(16), headers = 32 + read(20), at = 32;
  if (count > 1024 || headers > data.size()) {
    ok = false;
    return;
  }
  for (size_t j = 0; ok && j < count; j++) {
    size_t size = read(at + 4);
    if (size < 8 || !fits(at, size)) {
      ok = false;
      return;
    }
    if (read(at) == 0x19) {
      size_t start = read(at + 40, 8), length = read(at + 48, 8), n = read(at + 64);
      if (size < 72 || n > (size - 72) / 80) {
        ok = false;
        return;
      }
      size_t used = start ? 0 : headers;
      for (size_t k = 0; k < n; k++) {
        size_t entry = at + 72 + 80 * k;
        if (read(entry + 48)) used += read(entry + 40, 8);
      }
      add(label(at + 8, 16), start, length, n && used <= length ? length - used : 0);
    }
    at += size;
  }
}

void FileLayout::elf() {
  size_t at = read(32, 8), size = read(54, 2), count = read(56, 2);
  if (size < 56 || count > 1024) {
    ok = false;
    return;
  }
  for (size_t j = 0; ok && j < count; j++, at += size) {
    if (read(at) != 1) continue;
    unsigned flags = read(at + 4);
    add((flags & 1)   ? "Executable load segment"
        : (flags & 2) ? "Writable load segment"
                      : "Read-only load segment",
        read(at + 8, 8), read(at + 32, 8));
  }
}

void FileLayout::pe() {
  size_t at = read(60);
  if (read(at) != 0x4550) {
    ok = false;
    return;
  }
  size_t count = read(at + 6, 2);
  at += 24 + read(at + 20, 2);
  for (size_t j = 0; ok && j < count; j++, at += 40) {
    size_t raw = read(at + 16), used = read(at + 8);
    add(label(at, 8), read(at + 20), raw, used < raw ? raw - used : 0);
  }
}

void FileLayout::wasm() {
  constexpr const char *names[] = {"Custom", "Type",  "Import",  "Function", "Table", "Memory",     "Global",
                                   "Export", "Start", "Element", "Code",     "Data",  "Data count", "Tag"};
  add("Module header", 0, 8);
  while (ok && cursor < data.size()) {
    size_t at = cursor;
    unsigned id = read(at++, 1);
    size_t length = 0;
    for (int shift = 0;; shift += 7) {
      if (shift > 28) {
        ok = false;
        return;
      }
      unsigned c = read(at++, 1);
      length |= size_t(c & 127) << shift;
      if (!(c & 128)) break;
    }
    add(id < 14 ? names[id] : "Other section", cursor, at - cursor + length);
  }
}

void FileLayout::show(const char *path) {
  if (!Ftl::read_regular_file(path, data)) return;
  auto magic = read(0);
  if (magic == 0xfeedfacf) macho();
  else if (magic == 0x464c457f) elf();
  else if ((magic & 0xffff) == 0x5a4d) pe();
  else if (magic == 0x6d736100) wasm();
  else return;
  if (!ok || parts.empty()) return;
  if (cursor < data.size()) add("Other file data", cursor, data.size() - cursor);
  std::puts("\nOn-disk layout");
  for (auto &p : parts) {
    std::printf("%11zu bytes   %s", p.bytes, p.name.c_str());
    if (p.gap) std::printf("   (%zu padding bytes)", p.gap);
    std::putchar('\n');
  }
}

}
