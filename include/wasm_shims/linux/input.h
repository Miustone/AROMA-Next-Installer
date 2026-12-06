#ifndef ANI_WASM_LINUX_INPUT_H
#define ANI_WASM_LINUX_INPUT_H

#include <stdint.h>
#include <sys/time.h>

struct input_event {
  struct timeval time;
  uint16_t type;
  uint16_t code;
  int32_t  value;
};

struct input_absinfo {
  int32_t value;
  int32_t minimum;
  int32_t maximum;
  int32_t fuzz;
  int32_t flat;
  int32_t resolution;
};

struct ff_replay { uint16_t length; uint16_t delay; };
struct ff_trigger { uint16_t button; uint16_t interval; };
struct ff_rumble_effect { uint16_t strong_magnitude; uint16_t weak_magnitude; };
struct ff_envelope { uint16_t attack_length; uint16_t attack_level; uint16_t fade_length; uint16_t fade_level; };
struct ff_periodic_effect {
  uint16_t waveform; uint16_t period; int16_t magnitude; int16_t offset;
  uint16_t phase; struct ff_envelope envelope; uint32_t custom_len; int16_t * custom_data;
};
struct ff_effect {
  uint16_t type; int16_t id; uint16_t direction;
  struct ff_trigger trigger; struct ff_replay replay;
  union {
    struct ff_rumble_effect rumble;
    struct ff_periodic_effect periodic;
  } u;
};

#define EV_SYN          0x00
#define EV_KEY          0x01
#define EV_REL          0x02
#define EV_ABS          0x03
#define EV_MSC          0x04
#define EV_SW           0x05
#define EV_LED          0x11
#define EV_SND          0x12
#define EV_REP          0x14
#define EV_FF           0x15
#define EV_MAX          0x1f
#define EV_CNT          (EV_MAX + 1)

#define SYN_REPORT      0
#define SYN_MT_REPORT   2

#define KEY_ESC         1
#define KEY_BACKSPACE   14
#define KEY_LEFTBRACE   26
#define KEY_ENTER       28
#define KEY_LEFTSHIFT   42
#define KEY_CAPSLOCK    58
#define KEY_HOME        102
#define KEY_UP          103
#define KEY_LEFT        105
#define KEY_RIGHT       106
#define KEY_END         107
#define KEY_DOWN        108
#define KEY_VOLUMEDOWN  114
#define KEY_VOLUMEUP    115
#define KEY_POWER       116
#define KEY_MENU        139
#define KEY_BACK        158
#define KEY_HOMEPAGE    172
#define KEY_F21         191
#define KEY_CAMERA      212
#define KEY_SEARCH      217
#define KEY_SEND        231
#define KEY_CENTER      232
#define KEY_OK          0x160
#define BTN_MISC        0x100
#define BTN_MOUSE       0x110
#define BTN_JOYSTICK    0x120
#define BTN_DIGI        0x140
#define BTN_TOUCH       0x14a
#define KEY_MAX         0x2ff
#define KEY_CNT         (KEY_MAX + 1)

#define ABS_X               0x00
#define ABS_Y               0x01
#define ABS_PRESSURE        0x18
#define ABS_MT_SLOT         0x2f
#define ABS_MT_TOUCH_MAJOR  0x30
#define ABS_MT_WIDTH_MAJOR  0x32
#define ABS_MT_POSITION_X   0x35
#define ABS_MT_POSITION_Y   0x36
#define ABS_MT_TRACKING_ID  0x39
#define ABS_MT_PRESSURE     0x3a
#define ABS_MAX             0x3f
#define ABS_CNT             (ABS_MAX + 1)

#define FF_RUMBLE       0x50
#define FF_PERIODIC     0x51
#define FF_SINE         0x5a
#define FF_MAX          0x7f

#define EVIOCGNAME(len)        0
#define EVIOCGBIT(ev, len)     0
#define EVIOCGABS(abs)         0
#define EVIOCGEFFECTS          0
#define EVIOCSFF               0
#define EVIOCRMFF              0
#define EVIOCGRAB              0

#endif
