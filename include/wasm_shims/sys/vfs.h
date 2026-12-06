#ifndef ANI_WASM_SYS_VFS_H
#define ANI_WASM_SYS_VFS_H

#include <stdint.h>

struct statfs {
  unsigned long f_type;
  unsigned long f_bsize;
  uint64_t f_blocks;
  uint64_t f_bfree;
  uint64_t f_bavail;
  uint64_t f_files;
  uint64_t f_ffree;
  unsigned long f_namelen;
  unsigned long f_frsize;
};

static inline int statfs(const char * path, struct statfs * buf) {
  (void) path;
  if (!buf) return -1;
  buf->f_type = 0xEF53;
  buf->f_bsize = 4096;
  buf->f_blocks = 16ULL * 1024ULL * 1024ULL;
  buf->f_bfree  = 12ULL * 1024ULL * 1024ULL;
  buf->f_bavail = 12ULL * 1024ULL * 1024ULL;
  buf->f_files = 100000;
  buf->f_ffree = 90000;
  buf->f_namelen = 255;
  buf->f_frsize = 4096;
  return 0;
}

#endif
