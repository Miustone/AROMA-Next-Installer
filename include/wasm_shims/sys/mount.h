#ifndef ANI_WASM_SYS_MOUNT_H
#define ANI_WASM_SYS_MOUNT_H

#define MS_RDONLY  1
#define MS_REMOUNT 32
#define MNT_DETACH 2

static inline int mount(const char * src, const char * dst, const char * fstype,
                        unsigned long flags, const void * data) {
  (void) src; (void) dst; (void) fstype; (void) flags; (void) data;
  return -1;
}
static inline int umount(const char * target) { (void) target; return -1; }
static inline int umount2(const char * target, int flags) { (void) target; (void) flags; return -1; }

#endif
