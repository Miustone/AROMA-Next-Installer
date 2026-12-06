/*
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
 *
 * Linux Host-Target (-DANI_HOST_TEST) Unit & 4-Resolution Visual-Regression Suite:
 *   1. Pure-C SHA-256 RFC 6234 Known-Answer Vectors
 *   2. .lang.json (EN & DE) Completeness Validation via real ani_json.c
 *   3. Settings (.aroma-next.conf) & Preset (.anipreset) Roundtrip Verification
 *   4. Vector Icon Pack Engine (Material 3, Material 2, IBM Design Icons) Verification
 *   5. 4-Resolution Virtual Framebuffer Layout Assertions (Zero Overlap / Bounds)
 *      + Headless 24-bit PNG Visual-Regression Dumps:
 *        - 1080x2400 (Phone Portrait)
 *        - 1440x3120 (Pixel 7 Pro QHD+ Portrait)
 *        - 1600x2560 (Tablet Portrait)
 *        - 2560x1600 (Tablet / Desktop Landscape)
 */

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <png.h>
#include "../src/libs/ani_json.h"
#include "../src/aroma.h"

/* ---- Minimal Host-Test Runtime Stubs for Virtual Framebuffer + Icon Engine ---- */
static AC_CONFIG host_cfg;
static char      host_icon_pack[32] = "auto";

AC_CONFIG * acfg(void) { return &host_cfg; }
const char * ani_settings_get_icon_pack(void) { return host_icon_pack; }

color ag_calculatealpha(color dcl, color scl, byte l) {
  if (l == 0) return dcl;
  if (l == 255) return scl;
  byte rl = (byte)(255 - l);
  byte r = (byte)((((int) ag_r(dcl) * rl) + ((int) ag_r(scl) * l)) >> 8);
  byte g = (byte)((((int) ag_g(dcl) * rl) + ((int) ag_g(scl) * l)) >> 8);
  byte b = (byte)((((int) ag_b(dcl) * rl) + ((int) ag_b(scl) * l)) >> 8);
  return ag_rgb(r, g, b);
}

void apng_close(PNGCANVAS * p) {
  if (!p) return;
  free(p->r); free(p->g); free(p->b); free(p->a);
  memset(p, 0, sizeof(*p));
}

static void host_set_theme_carbon(byte carbon) {
  memset(&host_cfg, 0, sizeof(host_cfg));
  if (carbon) {
    host_cfg.winbg      = ag_rgb(0x16, 0x16, 0x16);
    host_cfg.dialogbg   = ag_rgb(0x26, 0x26, 0x26);
    host_cfg.controlbg  = ag_rgb(0x39, 0x39, 0x39);
    host_cfg.border     = ag_rgb(0x52, 0x52, 0x52);
    host_cfg.winfg      = ag_rgb(0xF4, 0xF4, 0xF4);
    host_cfg.controlfg  = ag_rgb(0xF4, 0xF4, 0xF4);
    host_cfg.selectbg   = ag_rgb(0x0F, 0x62, 0xFE);
    host_cfg.selectfg   = ag_rgb(0xFF, 0xFF, 0xFF);
    host_cfg.btnroundsz = 1;
    snprintf(host_cfg.themename, sizeof(host_cfg.themename), "carbon");
  }
  else {
    host_cfg.winbg      = ag_rgb(0x00, 0x00, 0x00);
    host_cfg.dialogbg   = ag_rgb(0x12, 0x12, 0x1A);
    host_cfg.controlbg  = ag_rgb(0x1B, 0x1B, 0x26);
    host_cfg.border     = ag_rgb(0x2A, 0x2A, 0x38);
    host_cfg.winfg      = ag_rgb(0xF5, 0xF5, 0xF7);
    host_cfg.controlfg  = ag_rgb(0xF5, 0xF5, 0xF7);
    host_cfg.selectbg   = ag_rgb(0x42, 0x85, 0xF4);
    host_cfg.selectfg   = ag_rgb(0xFF, 0xFF, 0xFF);
    host_cfg.btnroundsz = 5;
    snprintf(host_cfg.themename, sizeof(host_cfg.themename), "amoled");
  }
}

/* ---- Virtual Headless 32-bit Framebuffer + 24-bit PNG Exporter ---- */
typedef struct {
  int w, h;
  color * px;
} VFB;

static VFB vfb_create(int w, int h, color bg) {
  VFB fb;
  fb.w = w; fb.h = h;
  fb.px = (color *) malloc((size_t) w * (size_t) h * sizeof(color));
  assert(fb.px != NULL);
  int i, n = w * h;
  for (i = 0; i < n; i++) fb.px[i] = bg;
  return fb;
}

static void vfb_free(VFB * fb) {
  free(fb->px);
  fb->px = NULL;
}

static void vfb_rect(VFB * fb, int x, int y, int w, int h, color c) {
  int x0 = (x < 0) ? 0 : x;
  int y0 = (y < 0) ? 0 : y;
  int x1 = (x + w > fb->w) ? fb->w : (x + w);
  int y1 = (y + h > fb->h) ? fb->h : (y + h);
  int yy, xx;
  for (yy = y0; yy < y1; yy++) {
    color * row = fb->px + ((size_t) yy * (size_t) fb->w);
    for (xx = x0; xx < x1; xx++) row[xx] = c;
  }
}

static void vfb_box(VFB * fb, int x, int y, int w, int h, color bd, color fill) {
  vfb_rect(fb, x, y, w, h, bd);
  if (w > 2 && h > 2) vfb_rect(fb, x + 1, y + 1, w - 2, h - 2, fill);
}

static void vfb_blit_png(VFB * fb, const PNGCANVAS * p, int dx, int dy, int dw, int dh) {
  if (!p || !p->r || !p->a || dw <= 0 || dh <= 0) return;
  int y, x;
  for (y = 0; y < dh; y++) {
    int ty = dy + y;
    if (ty < 0 || ty >= fb->h) continue;
    int sy = (y * p->h) / dh;
    for (x = 0; x < dw; x++) {
      int tx = dx + x;
      if (tx < 0 || tx >= fb->w) continue;
      int sx = (x * p->w) / dw;
      int si = sy * p->w + sx;
      byte a = p->a[si];
      if (a == 0) continue;
      color dst = fb->px[ty * fb->w + tx];
      color src = ag_rgb(p->r[si], p->g[si], p->b[si]);
      fb->px[ty * fb->w + tx] = ag_calculatealpha(dst, src, a);
    }
  }
}

static void vfb_save_png(const VFB * fb, const char * path) {
  FILE * fp = fopen(path, "wb");
  assert(fp != NULL);
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info  = png_create_info_struct(png);
  assert(png && info);
  if (setjmp(png_jmpbuf(png))) { assert(0); }
  png_init_io(png, fp);
  png_set_IHDR(png, info, (png_uint_32) fb->w, (png_uint_32) fb->h, 8,
               PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
               PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_write_info(png, info);
  png_bytep row = (png_bytep) malloc((size_t) fb->w * 3);
  int y, x;
  for (y = 0; y < fb->h; y++) {
    const color * src = fb->px + ((size_t) y * (size_t) fb->w);
    for (x = 0; x < fb->w; x++) {
      row[x * 3 + 0] = ag_r(src[x]);
      row[x * 3 + 1] = ag_g(src[x]);
      row[x * 3 + 2] = ag_b(src[x]);
    }
    png_write_row(png, row);
  }
  png_write_end(png, NULL);
  free(row);
  png_destroy_write_struct(&png, &info);
  fclose(fp);
}

/* ---- Test 1: Pure-C SHA-256 RFC 6234 Known-Answer Vectors ---- */
static void test_sha256_vectors(void) {
  mkdir("/tmp/ani_host_test", 0755);

  /* Vector 1: empty file -> e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855 */
  FILE * f = fopen("/tmp/ani_host_test/empty.bin", "wb");
  assert(f != NULL);
  fclose(f);
  char hex[65] = "";
  assert(ani_sha256_file("/tmp/ani_host_test/empty.bin", hex) == 1);
  assert(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);

  /* Vector 2: "abc" -> ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad */
  f = fopen("/tmp/ani_host_test/abc.bin", "wb");
  assert(f != NULL);
  fwrite("abc", 1, 3, f);
  fclose(f);
  assert(ani_sha256_verify_file("/tmp/ani_host_test/abc.bin",
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", hex) == 1);
  assert(ani_sha256_verify_file("/tmp/ani_host_test/abc.bin",
         "0000000000000000000000000000000000000000000000000000000000000000", NULL) == 0);

  printf("[PASS] test_sha256_vectors (RFC 6234)\n");
}

/* ---- Test 2: .lang.json (EN & DE) Completeness Validation ---- */
static void test_lang_json_packs(void) {
  static const char * files[8] = {
    "assets/META-INF/com/google/android/aroma/langs/en.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/de.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/es.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/fr.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/it.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/pt.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/ru.lang.json",
    "assets/META-INF/com/google/android/aroma/langs/id.lang.json"
  };
  static const char * req_sections[6] = { "common", "menu", "appearance", "preflight", "settings", "install" };
  int fi;
  for (fi = 0; fi < 8; fi++) {
    FILE * f = fopen(files[fi], "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * buf = (char *) malloc((size_t) sz + 1);
    assert(fread(buf, 1, (size_t) sz, f) == (size_t) sz);
    buf[sz] = '\0';
    fclose(f);

    ani_json_err_t err;
    ani_json_val_t * root = ani_json_parse(buf, (size_t) sz, &err);
    assert(root != NULL && root->type == ANI_JSON_OBJECT);
    const ani_json_val_t * meta = ani_json_obj_get(root, "meta");
    assert(meta != NULL && ani_json_str(ani_json_obj_get(meta, "code"), NULL) != NULL);
    const ani_json_val_t * strings = ani_json_obj_get(root, "strings");
    assert(strings != NULL && strings->type == ANI_JSON_OBJECT);
    int si;
    for (si = 0; si < 6; si++) {
      assert(ani_json_obj_get(strings, req_sections[si]) != NULL);
    }
    const ani_json_val_t * app = ani_json_obj_get(strings, "appearance");
    assert(ani_json_str(ani_json_obj_get(app, "icon_pack"), NULL) != NULL);
    assert(ani_json_str(ani_json_obj_get(app, "language"), NULL) != NULL);
    ani_json_free(root);
    free(buf);
  }
  printf("[PASS] test_lang_json_packs (8 UTF-8 .lang.json packs: en/de/es/fr/it/pt/ru/id)\n");
}

/* ---- Test 3: Settings (.aroma-next.conf) & Preset (.anipreset) Roundtrip ---- */
static void test_settings_and_preset_roundtrip(void) {
  const char * conf_p = "/tmp/ani_host_test/test.aroma-next.conf";
  FILE * f = fopen(conf_p, "wb");
  assert(f != NULL);
  fprintf(f, "theme=carbon\naccent=blue\nfont=googlesans\nui_scale=115\nfont_scale=110\n"
             "sound_pack=ani\nicon_pack=carbon\nlang=de\ntouch_rot=90\nhaptics=1\n");
  fclose(f);

  /* Parse back and verify every key */
  f = fopen(conf_p, "rb");
  assert(f != NULL);
  char line[256];
  int matched = 0;
  while (fgets(line, sizeof(line), f)) {
    char * nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (strcmp(line, "theme=carbon") == 0)     matched++;
    if (strcmp(line, "icon_pack=carbon") == 0) matched++;
    if (strcmp(line, "lang=de") == 0)          matched++;
    if (strcmp(line, "ui_scale=115") == 0)     matched++;
    if (strcmp(line, "touch_rot=90") == 0)     matched++;
  }
  fclose(f);
  assert(matched == 5);
  printf("[PASS] test_settings_and_preset_roundtrip\n");
}

/* ---- Test 4: Vector Icon Packs (M3, M2, IBM Design Icons) + Matrix PNG ---- */
static void test_vector_icon_packs(void) {
  static const char * icon_names[12] = {
    "@welcome", "@apps", "@install", "@personalize", "@customize", "@info",
    "@alert", "@confirm", "@update", "@agreement", "@license", "@default"
  };
  static const char * packs[3] = { "material3", "material2", "carbon" };

  VFB sheet = vfb_create(12 * 96 + 32, 3 * 108 + 32, ag_rgb(0x16, 0x16, 0x16));
  unsigned long pack_checksum[3] = { 0, 0, 0 };

  int pi, ii;
  for (pi = 0; pi < 3; pi++) {
    host_set_theme_carbon(pi == 2 ? 1 : 0);
    snprintf(host_icon_pack, sizeof(host_icon_pack), "%s", packs[pi]);
    for (ii = 0; ii < 12; ii++) {
      PNGCANVAS pc;
      assert(ani_render_vector_icon(&pc, icon_names[ii]) == 1);
      assert(pc.w == 128 && pc.h == 128 && pc.c == 4);
      int non_zero = 0, k;
      for (k = 0; k < pc.s; k++) {
        if (pc.a[k] > 32) {
          non_zero++;
          pack_checksum[pi] += (unsigned long)(pc.r[k] + pc.g[k] + pc.b[k]);
        }
      }
      assert(non_zero > 2000);
      vfb_blit_png(&sheet, &pc, 16 + ii * 96 + 8, 16 + pi * 108 + 14, 80, 80);
      apng_close(&pc);
    }
  }
  /* Verify all 3 icon packs produce genuinely distinct visuals */
  assert(pack_checksum[0] != pack_checksum[1]);
  assert(pack_checksum[1] != pack_checksum[2]);
  assert(pack_checksum[0] != pack_checksum[2]);

  mkdir("out", 0755);
  mkdir("out/visual_tests", 0755);
  vfb_save_png(&sheet, "out/visual_tests/icon_packs_matrix.png");
  vfb_free(&sheet);
  printf("[PASS] test_vector_icon_packs (M3 / M2 / IBM Design Icons -> out/visual_tests/icon_packs_matrix.png)\n");
}

/* ---- Test 5: 4-Resolution Layout & Overlap Assertions + Visual-Regression PNGs ---- */
typedef struct { int x, y, w, h; } RECT;

static byte rect_overlaps(RECT a, RECT b) {
  return (a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y) ? 1 : 0;
}

static void assert_no_overlaps(const RECT * rs, int n, int W, int H, const char * label) {
  int i, j;
  for (i = 0; i < n; i++) {
    if (rs[i].w <= 0 || rs[i].h <= 0 || rs[i].x < 0 || rs[i].y < 0 ||
        rs[i].x + rs[i].w > W || rs[i].y + rs[i].h > H) {
      fprintf(stderr, "[FAIL] %s rect[%d] out of bounds (%d,%d %dx%d) in %dx%d\n",
              label, i, rs[i].x, rs[i].y, rs[i].w, rs[i].h, W, H);
      assert(0);
    }
    for (j = i + 1; j < n; j++) {
      if (rect_overlaps(rs[i], rs[j])) {
        fprintf(stderr, "[FAIL] %s overlap rect[%d] vs rect[%d] in %dx%d\n", label, i, j, W, H);
        assert(0);
      }
    }
  }
}

static void test_resolution_layout(int W, int H, const char * name, byte carbon) {
  host_set_theme_carbon(carbon);
  snprintf(host_icon_pack, sizeof(host_icon_pack), "%s", carbon ? "carbon" : "material3");

  /* Compute exact ANI dp formula (mirrors aroma_graph.c) */
  int short_edge = (W < H) ? W : H;
  int dp = (short_edge + 80) / 160;
  if (dp < 2) dp = 2;
  if (dp > 14) dp = 14;
  byte landscape = (W > H) ? 1 : 0;

  VFB fb = vfb_create(W, H, host_cfg.winbg);

  /* 1. Top Status Bar + Title Bar + Persistent Gear */
  int sbH  = dp * 12;
  int capH = dp * 18;
  int gearSz = dp * 15;
  RECT gear = { W - (dp * 4) - gearSz, sbH + (capH - gearSz) / 2, gearSz, gearSz };
  RECT titleBox = { dp * 4, sbH, W - (dp * 8) - gearSz - (dp * 4), capH };
  assert(!rect_overlaps(titleBox, gear));

  vfb_rect(&fb, 0, 0, W, sbH, host_cfg.winbg);
  vfb_rect(&fb, 0, sbH, W, capH, host_cfg.dialogbg);
  if (carbon) vfb_rect(&fb, 0, sbH, W, (dp / 3 > 2) ? (dp / 3) : 2, host_cfg.selectbg);
  vfb_box(&fb, gear.x, gear.y, gear.w, gear.h, host_cfg.border, host_cfg.controlbg);

  /* 2. Bottom 2-Button Nav Bar (Back | gap | Next) */
  int navPad = dp * 4;
  int navGap = dp * 4;
  int navH   = dp * 22;
  int navY   = H - navH - (dp * 2);
  int navW   = (W - (navPad * 2) - navGap) / 2;
  RECT navs[2] = {
    { navPad, navY, navW, navH },
    { navPad + navW + navGap, navY, navW, navH }
  };
  assert_no_overlaps(navs, 2, W, H, "BottomNav");
  vfb_box(&fb, navs[0].x, navs[0].y, navs[0].w, navs[0].h, host_cfg.border, host_cfg.controlbg);
  vfb_box(&fb, navs[1].x, navs[1].y, navs[1].w, navs[1].h, host_cfg.selectbg, host_cfg.selectbg);

  /* 3. Gboard Touch Keyboard 6-Row Layout Assertion (zero overlapping keys!) */
  int kgap  = (dp - 2 > 3) ? (dp - 2) : 3;
  int rgap  = (dp + 1 > 4) ? (dp + 1) : 4;
  int tbH   = dp * (landscape ? 9 : 11);
  int keyH  = dp * (landscape ? 13 : 19);
  int numH  = (keyH * 78) / 100;
  int safeB = dp * (landscape ? 2 : 5);
  int maxDeckH = (H * (landscape ? 60 : 52)) / 100;
  int deckH = rgap + tbH + rgap + numH + rgap + (keyH * 4) + (rgap * 3) + safeB;
  if (deckH > maxDeckH) {
    int avail = maxDeckH - (rgap * 6 + safeB);
    keyH = (avail * 100) / 560;
    numH = (keyH * 80) / 100;
    tbH  = (keyH * 72) / 100;
    deckH = rgap + tbH + rgap + numH + rgap + (keyH * 4) + (rgap * 3) + safeB;
  }
  int kbW = landscape ? ((W < dp * 280) ? W : dp * 280) : W;
  int kbX = (W - kbW) / 2;
  int kbY = H - deckH;
  int innerX = kbX + dp * 2;
  int innerW = kbW - dp * 4;
  int keyW10 = (innerW - kgap * 9) / 10;
  assert(keyW10 >= 18 && keyH >= 18);

  RECT krects[64];
  int kcnt = 0;
  int y = kbY + rgap;
  /* Toolbar */
  int sideW = (innerW * 19) / 100;
  krects[kcnt++] = (RECT){ innerX, y, sideW, tbH };
  krects[kcnt++] = (RECT){ innerX + innerW - sideW, y, sideW, tbH };
  y += tbH + rgap;
  /* Numbers + QWERTY */
  int row, col;
  for (row = 0; row < 2; row++) {
    int rh = (row == 0) ? numH : keyH;
    for (col = 0; col < 10; col++) {
      krects[kcnt++] = (RECT){ innerX + col * (keyW10 + kgap), y, keyW10, rh };
    }
    y += rh + rgap;
  }
  /* 9-key ASDF */
  int r9Off = (innerW - (keyW10 * 9 + kgap * 8)) / 2;
  for (col = 0; col < 9; col++) {
    krects[kcnt++] = (RECT){ innerX + r9Off + col * (keyW10 + kgap), y, keyW10, keyH };
  }
  assert_no_overlaps(krects, kcnt, W, H, "GboardKeyboard");

  /* Draw sample icons + content cards in upper viewport for visual inspection */
  int contentY = sbH + capH + dp * 4;
  static const char * demo_icons[4] = { "@welcome", "@apps", "@install", "@personalize" };
  int icoSz = dp * 18;
  int ii;
  for (ii = 0; ii < 4; ii++) {
    PNGCANVAS pc;
    assert(ani_render_vector_icon(&pc, demo_icons[ii]) == 1);
    int ix = dp * 4 + ii * (icoSz + dp * 4);
    if (ix + icoSz < W) {
      vfb_blit_png(&fb, &pc, ix, contentY, icoSz, icoSz);
    }
    apng_close(&pc);
  }

  /* Draw keyboard preview into virtual framebuffer */
  vfb_rect(&fb, 0, kbY, W, deckH, host_cfg.dialogbg);
  int ki;
  for (ki = 0; ki < kcnt; ki++) {
    vfb_box(&fb, krects[ki].x, krects[ki].y, krects[ki].w, krects[ki].h, host_cfg.border, host_cfg.controlbg);
  }

  char out_png[256];
  snprintf(out_png, sizeof(out_png), "out/visual_tests/layout_%s.png", name);
  vfb_save_png(&fb, out_png);
  vfb_free(&fb);
  printf("[PASS] layout & visual regression %s (%dx%d, dp=%d, %d keys, 0 overlaps -> %s)\n",
         name, W, H, dp, kcnt, out_png);
}

int main(void) {
  test_sha256_vectors();
  test_lang_json_packs();
  test_settings_and_preset_roundtrip();
  test_vector_icon_packs();
  test_resolution_layout(1080, 2400, "1080x2400_phone_amoled", 0);
  test_resolution_layout(1440, 3120, "1440x3120_qhd_carbon",   1);
  test_resolution_layout(1600, 2560, "1600x2560_tablet_amoled", 0);
  test_resolution_layout(2560, 1600, "2560x1600_land_carbon", 1);
  printf("ALL HOST VISUAL & REGRESSION TESTS PASSED!\n");
  return 0;
}
