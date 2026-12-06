/*
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Native PC Desktop Simulator Backend (SDL2 + Headless PNG Capture).
 *
 * Compiled only when -DANI_DESKTOP_SIM is enabled (never linked into Android
 * recovery/BOOTMODE binaries). Allows developers to test any AROMA-Next ZIP,
 * aroma-config, or ani-wizard.json directly on a PC with mouse-as-touch,
 * scroll-wheel swipe, keyboard shortcuts, and resolution presets:
 *   ani-sim [--res 1080x2400|1440x3120|1600x2560|2560x1600] <installer.zip>
 *   ani-sim --headless-shot out.png --res 1080x2400 <installer.zip>
 */

#ifdef ANI_DESKTOP_SIM

#include <SDL2/SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include <linux/input.h>
#include <png.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "../aroma.h"

#ifdef __EMSCRIPTEN__
/* Minimal stubs for Android/DRM hardware backends when compiled to WebAssembly */
unsigned char ag_drm_init(int * a, int * b, int * c, unsigned char ** d, unsigned char * e) { (void)a;(void)b;(void)c;(void)d;(void)e; return 0; }
unsigned char * ag_drm_backbuf(void) { return NULL; }
int ag_drm_vrefresh(void) { return 60; }
void ag_drm_flush(void) {}
void ag_drm_close(void) {}
void ag_drm_emergency_close(void) {}

unsigned char ag_android_is_booted_env(void) { return 0; }
unsigned char ag_android_is_active(void) { return 0; }
unsigned char ag_android_init(int * a, int * b, int * c, unsigned char ** d, unsigned char * e) { (void)a;(void)b;(void)c;(void)d;(void)e; return 0; }
int ag_android_vrefresh(void) { return 60; }
unsigned char ag_android_has_tz(void) { return 0; }
int ag_android_tz_offset_min(void) { return 0; }
void ag_android_flush(void) {}
unsigned char ag_android_play_pcm(const short * a, unsigned int b, unsigned int c, unsigned int d) { (void)a;(void)b;(void)c;(void)d; return 0; }
void ag_android_keep_awake(void) {}
unsigned char ag_android_set_brightness(int p) { (void)p; return 0; }
void ag_android_emergency_close(void) {}
void ag_android_close(void) {}
int ag_android_fetch_url(const char * u, const char * d) { (void)u;(void)d; return 127; }

static int  g_sim_req_w = 1080;
static int  g_sim_req_h = 2400;
static unsigned char * g_sdl_fb = NULL;
static int g_sdl_w = 0;
static int g_sdl_h = 0;
static SDL_Window *   g_wasm_win = NULL;
static SDL_Renderer * g_wasm_ren = NULL;
static SDL_Texture *  g_wasm_tex = NULL;
static int g_wasm_mouse_down = 0;

void ag_sdl_set_config(int w, int h, const char * headless_png) {
  (void) headless_png;
  if (w >= 480 && w <= 4096 && h >= 480 && h <= 4096) {
    g_sim_req_w = w;
    g_sim_req_h = h;
  }
}

EMSCRIPTEN_KEEPALIVE
void ani_wasm_key(int keycode) {
  ani_sim_post_key(keycode, 1);
  ani_sim_post_key(keycode, 0);
}

unsigned char ag_sdl_init(int * out_w, int * out_h, int * out_pitch,
                          unsigned char ** out_map, unsigned char * out_shifts) {
  g_sdl_w = g_sim_req_w;
  g_sdl_h = g_sim_req_h;
  g_sdl_fb = (unsigned char *) calloc((size_t) g_sdl_w * (size_t) g_sdl_h, 4u);
  if (!g_sdl_fb) return 0;

  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    free(g_sdl_fb);
    g_sdl_fb = NULL;
    return 0;
  }

  g_wasm_win = SDL_CreateWindow("AROMA-Next Web Simulator",
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                g_sdl_w, g_sdl_h, SDL_WINDOW_SHOWN);
  if (!g_wasm_win) {
    free(g_sdl_fb);
    g_sdl_fb = NULL;
    return 0;
  }
  g_wasm_ren = SDL_CreateRenderer(g_wasm_win, -1, SDL_RENDERER_ACCELERATED);
  if (!g_wasm_ren) {
    g_wasm_ren = SDL_CreateRenderer(g_wasm_win, -1, SDL_RENDERER_SOFTWARE);
  }
  g_wasm_tex = SDL_CreateTexture(g_wasm_ren, SDL_PIXELFORMAT_ABGR8888,
                                 SDL_TEXTUREACCESS_STREAMING, g_sdl_w, g_sdl_h);
  if (!g_wasm_ren || !g_wasm_tex) {
    free(g_sdl_fb);
    g_sdl_fb = NULL;
    return 0;
  }

  *out_w = g_sdl_w;
  *out_h = g_sdl_h;
  *out_pitch = g_sdl_w * 4;
  *out_map = g_sdl_fb;
  out_shifts[0] = 0;
  out_shifts[1] = 8;
  out_shifts[2] = 16;
  out_shifts[3] = 24;
  return 1;
}

void ag_sdl_flush(void) {
  if (!g_sdl_fb || !g_wasm_tex || !g_wasm_ren) return;
  SDL_UpdateTexture(g_wasm_tex, NULL, g_sdl_fb, g_sdl_w * 4);
  SDL_RenderClear(g_wasm_ren);
  SDL_RenderCopy(g_wasm_ren, g_wasm_tex, NULL, NULL);
  SDL_RenderPresent(g_wasm_ren);
}

void ag_sdl_wasm_pump(void) {
  SDL_Event ev;
  int cw = g_sdl_w, ch = g_sdl_h;
  if (g_wasm_win) {
    SDL_GetWindowSize(g_wasm_win, &cw, &ch);
    if (cw < 1) cw = g_sdl_w;
    if (ch < 1) ch = g_sdl_h;
  }
  while (SDL_PollEvent(&ev)) {
    if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
      int fx = (int)((long long) ev.button.x * g_sdl_w / cw);
      int fy = (int)((long long) ev.button.y * g_sdl_h / ch);
      g_wasm_mouse_down = 1;
      ani_sim_post_touch(fx, fy, 1);
    }
    else if (ev.type == SDL_MOUSEMOTION && g_wasm_mouse_down) {
      int fx = (int)((long long) ev.motion.x * g_sdl_w / cw);
      int fy = (int)((long long) ev.motion.y * g_sdl_h / ch);
      ani_sim_post_touch(fx, fy, 2);
    }
    else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
      int fx = (int)((long long) ev.button.x * g_sdl_w / cw);
      int fy = (int)((long long) ev.button.y * g_sdl_h / ch);
      g_wasm_mouse_down = 0;
      ani_sim_post_touch(fx, fy, 0);
    }
    else if (ev.type == SDL_FINGERDOWN) {
      int fx = (int)(ev.tfinger.x * (float) g_sdl_w);
      int fy = (int)(ev.tfinger.y * (float) g_sdl_h);
      ani_sim_post_touch(fx, fy, 1);
    }
    else if (ev.type == SDL_FINGERMOTION) {
      int fx = (int)(ev.tfinger.x * (float) g_sdl_w);
      int fy = (int)(ev.tfinger.y * (float) g_sdl_h);
      ani_sim_post_touch(fx, fy, 2);
    }
    else if (ev.type == SDL_FINGERUP) {
      int fx = (int)(ev.tfinger.x * (float) g_sdl_w);
      int fy = (int)(ev.tfinger.y * (float) g_sdl_h);
      ani_sim_post_touch(fx, fy, 0);
    }
    else if (ev.type == SDL_MOUSEWHEEL) {
      int mx = 0, my = 0;
      SDL_GetMouseState(&mx, &my);
      int fx = (int)((long long) mx * g_sdl_w / cw);
      int fy = (int)((long long) my * g_sdl_h / ch);
      int dy = (ev.wheel.y > 0) ? (g_sdl_h / 9) : -(g_sdl_h / 9);
      ani_sim_post_touch(fx, fy, 1);
      ani_sim_post_touch(fx, fy + dy / 2, 2);
      ani_sim_post_touch(fx, fy + dy, 2);
      ani_sim_post_touch(fx, fy + dy, 0);
    }
    else if (ev.type == SDL_KEYDOWN) {
      SDL_Keycode k = ev.key.keysym.sym;
      if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) {
        ani_sim_post_key(KEY_BACK, 1);
        ani_sim_post_key(KEY_BACK, 0);
      }
      else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
        ani_sim_post_key(KEY_POWER, 1);
        ani_sim_post_key(KEY_POWER, 0);
      }
      else if (k == SDLK_UP) {
        ani_sim_post_key(KEY_VOLUMEUP, 1);
        ani_sim_post_key(KEY_VOLUMEUP, 0);
      }
      else if (k == SDLK_DOWN) {
        ani_sim_post_key(KEY_VOLUMEDOWN, 1);
        ani_sim_post_key(KEY_VOLUMEDOWN, 0);
      }
    }
  }
  emscripten_sleep(16);
}

void ag_sdl_close(void) {
  if (g_wasm_tex) { SDL_DestroyTexture(g_wasm_tex); g_wasm_tex = NULL; }
  if (g_wasm_ren) { SDL_DestroyRenderer(g_wasm_ren); g_wasm_ren = NULL; }
  if (g_wasm_win) { SDL_DestroyWindow(g_wasm_win); g_wasm_win = NULL; }
  free(g_sdl_fb);
  g_sdl_fb = NULL;
  SDL_Quit();
}

#else /* Native Linux SDL2 Desktop Simulator */

static int  g_sim_req_w = 1080;
static int  g_sim_req_h = 2400;
static char g_sim_headless_path[512] = "";
static int  g_sim_headless_frames = 0;
static long long g_sim_start_ms = 0;

static unsigned char * g_sdl_fb = NULL;
static int g_sdl_w = 0;
static int g_sdl_h = 0;
static volatile int g_sdl_running = 0;
static volatile int g_sdl_dirty = 0;
static volatile int g_sdl_ready = 0;
static volatile int g_sdl_init_ok = 0;

static pthread_t       g_sdl_thread;
static pthread_mutex_t g_sdl_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_sdl_cond = PTHREAD_COND_INITIALIZER;

static long long ag_sdl_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ((long long) ts.tv_sec * 1000LL) + ((long long) ts.tv_nsec / 1000000LL);
}

void ag_sdl_set_config(int w, int h, const char * headless_png) {
  if (w >= 480 && w <= 4096 && h >= 480 && h <= 4096) {
    g_sim_req_w = w;
    g_sim_req_h = h;
  }
  if (headless_png && headless_png[0]) {
    snprintf(g_sim_headless_path, sizeof(g_sim_headless_path), "%s", headless_png);
  }
}

static int ag_sdl_save_rgba_png(const char * path, const unsigned char * rgba, int w, int h) {
  FILE * fp = fopen(path, "wb");
  if (!fp) return 0;
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  if (!png) { fclose(fp); return 0; }
  png_infop info = png_create_info_struct(png);
  if (!info) { png_destroy_write_struct(&png, NULL); fclose(fp); return 0; }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_write_struct(&png, &info);
    fclose(fp);
    return 0;
  }
  png_init_io(png, fp);
  png_set_IHDR(png, info, (png_uint_32) w, (png_uint_32) h, 8,
               PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
               PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(png, info);
  int y;
  for (y = 0; y < h; y++) {
    png_write_row(png, (png_const_bytep)(rgba + (size_t) y * (size_t) w * 4u));
  }
  png_write_end(png, NULL);
  png_destroy_write_struct(&png, &info);
  fclose(fp);
  return 1;
}

static int ag_sdl_is_frame_nonblack(const unsigned char * rgba, int w, int h) {
  int step = (w * h) / 64;
  if (step < 1) step = 1;
  int lit = 0;
  int i;
  for (i = 0; i < w * h; i += step) {
    const unsigned char * p = rgba + (size_t) i * 4u;
    if (p[0] > 18 || p[1] > 18 || p[2] > 18) lit++;
  }
  return (lit >= 6);
}

static void * ag_sdl_loop(void * arg) {
  (void) arg;
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    fprintf(stderr, "[ani-sim] SDL_Init failed: %s\n", SDL_GetError());
    pthread_mutex_lock(&g_sdl_lock);
    g_sdl_init_ok = 0;
    g_sdl_ready = 1;
    pthread_cond_signal(&g_sdl_cond);
    pthread_mutex_unlock(&g_sdl_lock);
    return NULL;
  }

  SDL_DisplayMode dm;
  int max_w = 1400, max_h = 900;
  if (SDL_GetCurrentDisplayMode(0, &dm) == 0 && dm.w > 320 && dm.h > 320) {
    max_w = (int)(dm.w * 0.88);
    max_h = (int)(dm.h * 0.88);
  }
  double sx = (double) max_w / (double) g_sdl_w;
  double sy = (double) max_h / (double) g_sdl_h;
  double scale = (sx < sy) ? sx : sy;
  if (scale > 1.0) scale = 1.0;
  int win_w = (int)(g_sdl_w * scale);
  int win_h = (int)(g_sdl_h * scale);
  if (win_w < 320) win_w = 320;
  if (win_h < 320) win_h = 320;

  char title[128];
  snprintf(title, sizeof(title), "AROMA-Next Simulator (%dx%d) — Mouse=Touch | F12=Shot | Esc=Back", g_sdl_w, g_sdl_h);

  SDL_Window * win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      win_w, win_h, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
  if (!win) {
    fprintf(stderr, "[ani-sim] SDL_CreateWindow failed: %s\n", SDL_GetError());
    SDL_Quit();
    pthread_mutex_lock(&g_sdl_lock);
    g_sdl_init_ok = 0;
    g_sdl_ready = 1;
    pthread_cond_signal(&g_sdl_cond);
    pthread_mutex_unlock(&g_sdl_lock);
    return NULL;
  }

  SDL_Renderer * ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren) {
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  }
  SDL_Texture * tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, g_sdl_w, g_sdl_h);
  if (!ren || !tex) {
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    pthread_mutex_lock(&g_sdl_lock);
    g_sdl_init_ok = 0;
    g_sdl_ready = 1;
    pthread_cond_signal(&g_sdl_cond);
    pthread_mutex_unlock(&g_sdl_lock);
    return NULL;
  }

  pthread_mutex_lock(&g_sdl_lock);
  g_sdl_init_ok = 1;
  g_sdl_ready = 1;
  pthread_cond_signal(&g_sdl_cond);
  pthread_mutex_unlock(&g_sdl_lock);

  int mouse_down = 0;
  int shot_idx = 1;
  unsigned char * snap = (unsigned char *) malloc((size_t) g_sdl_w * (size_t) g_sdl_h * 4u);

  while (g_sdl_running) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      int cw = win_w, ch = win_h;
      SDL_GetWindowSize(win, &cw, &ch);
      if (cw < 1) cw = 1;
      if (ch < 1) ch = 1;

      if (ev.type == SDL_QUIT) {
        g_sdl_running = 0;
        _exit(0);
      }
      else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
        int fx = (int)((long long) ev.button.x * g_sdl_w / cw);
        int fy = (int)((long long) ev.button.y * g_sdl_h / ch);
        mouse_down = 1;
        ani_sim_post_touch(fx, fy, 1);
      }
      else if (ev.type == SDL_MOUSEMOTION && mouse_down) {
        int fx = (int)((long long) ev.motion.x * g_sdl_w / cw);
        int fy = (int)((long long) ev.motion.y * g_sdl_h / ch);
        ani_sim_post_touch(fx, fy, 2);
      }
      else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
        int fx = (int)((long long) ev.button.x * g_sdl_w / cw);
        int fy = (int)((long long) ev.button.y * g_sdl_h / ch);
        mouse_down = 0;
        ani_sim_post_touch(fx, fy, 0);
      }
      else if (ev.type == SDL_MOUSEWHEEL) {
        int mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        int fx = (int)((long long) mx * g_sdl_w / cw);
        int fy = (int)((long long) my * g_sdl_h / ch);
        int dy = (ev.wheel.y > 0) ? (g_sdl_h / 9) : -(g_sdl_h / 9);
        ani_sim_post_touch(fx, fy, 1);
        ani_sim_post_touch(fx, fy + dy / 2, 2);
        ani_sim_post_touch(fx, fy + dy, 2);
        ani_sim_post_touch(fx, fy + dy, 0);
      }
      else if (ev.type == SDL_KEYDOWN) {
        SDL_Keycode k = ev.key.keysym.sym;
        if (k == SDLK_ESCAPE || k == SDLK_BACKSPACE) {
          ani_sim_post_key(KEY_BACK, 1);
          ani_sim_post_key(KEY_BACK, 0);
        }
        else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) {
          ani_sim_post_key(KEY_POWER, 1);
          ani_sim_post_key(KEY_POWER, 0);
        }
        else if (k == SDLK_UP) {
          ani_sim_post_key(KEY_VOLUMEUP, 1);
          ani_sim_post_key(KEY_VOLUMEUP, 0);
        }
        else if (k == SDLK_DOWN) {
          ani_sim_post_key(KEY_VOLUMEDOWN, 1);
          ani_sim_post_key(KEY_VOLUMEDOWN, 0);
        }
        else if (k == SDLK_F12 && snap != NULL) {
          char path[128];
          snprintf(path, sizeof(path), "ani-sim-shot-%03d.png", shot_idx++);
          pthread_mutex_lock(&g_sdl_lock);
          memcpy(snap, g_sdl_fb, (size_t) g_sdl_w * (size_t) g_sdl_h * 4u);
          pthread_mutex_unlock(&g_sdl_lock);
          if (ag_sdl_save_rgba_png(path, snap, g_sdl_w, g_sdl_h)) {
            printf("[ani-sim] Saved screenshot: %s\n", path);
          }
        }
        else if (k == SDLK_q && (ev.key.keysym.mod & KMOD_CTRL)) {
          g_sdl_running = 0;
          _exit(0);
        }
      }
    }

    int do_present = 0;
    pthread_mutex_lock(&g_sdl_lock);
    if (g_sdl_dirty && g_sdl_fb && snap) {
      memcpy(snap, g_sdl_fb, (size_t) g_sdl_w * (size_t) g_sdl_h * 4u);
      g_sdl_dirty = 0;
      do_present = 1;
    }
    pthread_mutex_unlock(&g_sdl_lock);

    if (do_present) {
      SDL_UpdateTexture(tex, NULL, snap, g_sdl_w * 4);
      SDL_RenderClear(ren);
      SDL_RenderCopy(ren, tex, NULL, NULL);
      SDL_RenderPresent(ren);
    }
    SDL_Delay(12);
  }

  free(snap);
  SDL_DestroyTexture(tex);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return NULL;
}

static void * ag_sdl_headless_timer(void * arg) {
  (void) arg;
  /* Wait for startup splash (~2.2s) + Welcome screen render to settle, then snapshot cleanly */
  usleep(2800000);
  if (g_sdl_fb && g_sim_headless_path[0]) {
    pthread_mutex_lock(&g_sdl_lock);
    int ok = ag_sdl_save_rgba_png(g_sim_headless_path, g_sdl_fb, g_sdl_w, g_sdl_h);
    pthread_mutex_unlock(&g_sdl_lock);
    if (ok) {
      printf("[ani-sim] Saved headless screenshot: %s (%dx%d, frames=%d)\n",
             g_sim_headless_path, g_sdl_w, g_sdl_h, g_sim_headless_frames);
      fflush(stdout);
      _exit(0);
    }
    _exit(2);
  }
  return NULL;
}

unsigned char ag_sdl_init(int * out_w, int * out_h, int * out_pitch,
                          unsigned char ** out_map, unsigned char * out_shifts) {
  g_sdl_w = g_sim_req_w;
  g_sdl_h = g_sim_req_h;
  g_sdl_fb = (unsigned char *) calloc((size_t) g_sdl_w * (size_t) g_sdl_h, 4u);
  if (!g_sdl_fb) return 0;

  *out_w = g_sdl_w;
  *out_h = g_sdl_h;
  *out_pitch = g_sdl_w * 4;
  *out_map = g_sdl_fb;
  out_shifts[0] = 0;  /* R */
  out_shifts[1] = 8;  /* G */
  out_shifts[2] = 16; /* B */
  out_shifts[3] = 24; /* A */

  g_sim_start_ms = ag_sdl_now_ms();
  g_sim_headless_frames = 0;

  if (g_sim_headless_path[0]) {
    g_sdl_running = 1;
    pthread_t ht;
    if (pthread_create(&ht, NULL, ag_sdl_headless_timer, NULL) == 0) {
      pthread_detach(ht);
    }
    return 1;
  }

  g_sdl_running = 1;
  g_sdl_ready = 0;
  g_sdl_init_ok = 0;
  if (pthread_create(&g_sdl_thread, NULL, ag_sdl_loop, NULL) != 0) {
    free(g_sdl_fb);
    g_sdl_fb = NULL;
    g_sdl_running = 0;
    return 0;
  }
  pthread_mutex_lock(&g_sdl_lock);
  while (!g_sdl_ready) {
    pthread_cond_wait(&g_sdl_cond, &g_sdl_lock);
  }
  int ok = g_sdl_init_ok;
  pthread_mutex_unlock(&g_sdl_lock);

  if (!ok) {
    pthread_join(g_sdl_thread, NULL);
    free(g_sdl_fb);
    g_sdl_fb = NULL;
    g_sdl_running = 0;
    return 0;
  }
  return 1;
}

void ag_sdl_flush(void) {
  if (!g_sdl_fb) return;
  if (g_sim_headless_path[0]) {
    g_sim_headless_frames++;
    return;
  }

  pthread_mutex_lock(&g_sdl_lock);
  g_sdl_dirty = 1;
  pthread_mutex_unlock(&g_sdl_lock);
}

void ag_sdl_close(void) {
  if (!g_sdl_running) return;
  g_sdl_running = 0;
  if (!g_sim_headless_path[0]) {
    pthread_join(g_sdl_thread, NULL);
  }
  free(g_sdl_fb);
  g_sdl_fb = NULL;
}

#endif /* !__EMSCRIPTEN__ */
#endif /* ANI_DESKTOP_SIM */
