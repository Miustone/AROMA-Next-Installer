#ifndef ANI_WASM_SYS_SYSCALL_H
#define ANI_WASM_SYS_SYSCALL_H

#define __NR_reboot 142
static inline long syscall(long number, ...) {
  (void) number;
  return -1;
}

#endif
