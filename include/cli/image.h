#pragma once

#include "support/containers.h"

namespace Flua {

struct FileLayout {
  struct Part {
    String name;
    size_t bytes, gap;
  };
  String data;
  Vec<Part> parts;
  size_t cursor = 0;
  bool ok = true;

  bool fits(size_t at, size_t n) const;
  u64 read(size_t at, size_t width = 4);
  String label(size_t at, size_t size);
  void add(String name, size_t offset, size_t length, size_t gap = 0);

  void macho();
  void elf();
  void pe();
  void wasm();
  void show(const char *path);
};

}
