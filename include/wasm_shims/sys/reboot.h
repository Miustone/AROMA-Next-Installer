#ifndef ANI_WASM_SYS_REBOOT_H
#define ANI_WASM_SYS_REBOOT_H

#define RB_AUTOBOOT 0x01234567
static inline int reboot(int cmd) { (void) cmd; return -1; }

#endif
