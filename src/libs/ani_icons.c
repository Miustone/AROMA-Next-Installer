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
 * Resolution-Independent Procedural Vector (SDF) Icon Pack Engine:
 *   - Pack 0 ("auto")      : IBM Design Icons on Carbon theme, Material 3 elsewhere
 *   - Pack 1 ("material3") : Material 3 Expressive tonal squircle + live Accent glyph
 *   - Pack 2 ("material2") : Material 2 Classic bold Accent-filled badge + crisp contrast glyph
 *   - Pack 3 ("carbon")    : IBM Design Language 0px architectural tile + thin-stroke pictograms
 *
 * Zero PNG bloat, infinite sharpness from 75% to 200% UI-Scale, 100% live Accent & Theme reactive.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../aroma.h"

/* Icon IDs */
enum {
  AICO_NONE = 0,
  AICO_WELCOME,
  AICO_APPS,
  AICO_INSTALL,
  AICO_PERSONALIZE,
  AICO_CUSTOMIZE,
  AICO_INFO,
  AICO_ALERT,
  AICO_CONFIRM,
  AICO_UPDATE,
  AICO_AGREEMENT,
  AICO_LICENSE,
  AICO_DEFAULT,
  AICO_NEXT,
  AICO_BACK,
  AICO_MENU
};

static int ani_icon_id_from_name(const char * name) {
  if (!name || !name[0]) return AICO_NONE;
  if (name[0] == '@') name++;
  if (strncmp(name, "icons/", 6) == 0) name += 6;

  if (strcmp(name, "welcome") == 0)       return AICO_WELCOME;
  if (strcmp(name, "apps") == 0)          return AICO_APPS;
  if (strcmp(name, "install") == 0)       return AICO_INSTALL;
  if (strcmp(name, "installbutton") == 0) return AICO_INSTALL;
  if (strcmp(name, "personalize") == 0)   return AICO_PERSONALIZE;
  if (strcmp(name, "customize") == 0)     return AICO_CUSTOMIZE;
  if (strcmp(name, "info") == 0)          return AICO_INFO;
  if (strcmp(name, "alert") == 0)         return AICO_ALERT;
  if (strcmp(name, "confirm") == 0)       return AICO_CONFIRM;
  if (strcmp(name, "finish") == 0)        return AICO_CONFIRM;
  if (strcmp(name, "update") == 0)        return AICO_UPDATE;
  if (strcmp(name, "agreement") == 0)     return AICO_AGREEMENT;
  if (strcmp(name, "license") == 0)       return AICO_LICENSE;
  if (strcmp(name, "default") == 0)       return AICO_DEFAULT;
  if (strcmp(name, "next") == 0)          return AICO_NEXT;
  if (strcmp(name, "back") == 0)          return AICO_BACK;
  if (strcmp(name, "menu") == 0)          return AICO_MENU;
  return AICO_NONE;
}

/* Resolve effective pack: 0=material3, 1=material2, 2=carbon */
static int ani_effective_icon_pack(void) {
  const char * p = ani_settings_get_icon_pack();
  if (p && strcmp(p, "carbon") == 0)    return 2;
  if (p && strcmp(p, "material2") == 0) return 1;
  if (p && strcmp(p, "material3") == 0) return 0;
  /* "auto": match IBM Carbon theme automatically */
  return aui_is_carbon() ? 2 : 0;
}

/* ---- 2D Signed Distance Field (SDF) Primitives in normalized [-1, +1] space ---- */

static inline float sd_clamp(float v, float lo, float hi) {
  return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float sd_min(float a, float b) { return (a < b) ? a : b; }
static inline float sd_max(float a, float b) { return (a > b) ? a : b; }

static float sd_circle(float x, float y, float cx, float cy, float r) {
  float dx = x - cx, dy = y - cy;
  return sqrtf(dx * dx + dy * dy) - r;
}

static float sd_ring(float x, float y, float cx, float cy, float r, float half_t) {
  return fabsf(sd_circle(x, y, cx, cy, r)) - half_t;
}

static float sd_rbox(float x, float y, float cx, float cy, float bx, float by, float r) {
  float qx = fabsf(x - cx) - bx + r;
  float qy = fabsf(y - cy) - by + r;
  float ox = (qx > 0.0f) ? qx : 0.0f;
  float oy = (qy > 0.0f) ? qy : 0.0f;
  float ins = sd_min(sd_max(qx, qy), 0.0f);
  return sqrtf(ox * ox + oy * oy) + ins - r;
}

static float sd_rbox_outline(float x, float y, float cx, float cy, float bx, float by, float r, float half_t) {
  return fabsf(sd_rbox(x, y, cx, cy, bx, by, r)) - half_t;
}

static float sd_seg(float x, float y, float ax, float ay, float bx, float by, float half_t) {
  float pax = x - ax, pay = y - ay;
  float bax = bx - ax, bay = by - ay;
  float denom = bax * bax + bay * bay;
  float h = (denom > 1e-6f) ? sd_clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
  float dx = pax - bax * h;
  float dy = pay - bay * h;
  return sqrtf(dx * dx + dy * dy) - half_t;
}

/* Evaluates SDF for the foreground glyph of `icon_id` (returns signed distance; <0 is inside).
 * Also sets *accent_hit = 1 on secondary IBM Carbon accent details. */
static float ani_eval_glyph_sdf(int icon_id, float x, float y, float sw, byte is_carbon, byte * accent_hit) {
  float d = 10.0f;
  *accent_hit = 0;

  switch (icon_id) {
    case AICO_WELCOME: {
      /* 4-point sparkle + clean outer frame/accent dot */
      float ax = fabsf(x), ay = fabsf(y);
      float s1 = sd_seg(x, y, 0.0f, -0.52f, 0.0f, 0.52f, sw);
      float s2 = sd_seg(x, y, -0.52f, 0.0f, 0.52f, 0.0f, sw);
      float diag = (ax + ay - 0.34f) * 0.7071f;
      if (is_carbon) {
        /* Crisp IBM Carbon geometric 8-point star + outer square accent */
        float d1 = sd_seg(x, y, -0.34f, -0.34f, 0.34f, 0.34f, sw * 0.75f);
        float d2 = sd_seg(x, y, -0.34f, 0.34f, 0.34f, -0.34f, sw * 0.75f);
        d = sd_min(sd_min(s1, s2), sd_min(d1, d2));
        float dot = sd_circle(x, y, 0.44f, -0.44f, sw * 1.35f);
        if (dot < d) { d = dot; *accent_hit = 1; }
      }
      else {
        /* Material sparkle diamond */
        float star = sd_min(sd_min(s1, s2), fabsf(diag) - sw * 0.9f);
        float core = sd_max(diag, -0.18f);
        d = sd_min(star, core);
        float mini = sd_circle(x, y, 0.42f, -0.42f, sw * 1.15f);
        d = sd_min(d, mini);
      }
    } break;

    case AICO_APPS: {
      /* 2x2 grid of tiles */
      float r = is_carbon ? 0.0f : 0.06f;
      float s = 0.20f;
      float o = 0.28f;
      float t1 = is_carbon ? sd_rbox_outline(x, y, -o, -o, s, s, r, sw) : sd_rbox(x, y, -o, -o, s, s, r);
      float t2 = is_carbon ? sd_rbox(x, y,  o, -o, s, s, r)             : sd_rbox(x, y,  o, -o, s, s, r);
      float t3 = is_carbon ? sd_rbox_outline(x, y, -o,  o, s, s, r, sw) : sd_rbox(x, y, -o,  o, s, s, r);
      float t4 = is_carbon ? sd_rbox_outline(x, y,  o,  o, s, s, r, sw) : sd_rbox(x, y,  o,  o, s, s, r);
      d = sd_min(sd_min(t1, t3), t4);
      if (t2 < d) { d = t2; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_INSTALL: {
      /* Downward arrow into tray */
      float shaft = sd_seg(x, y, 0.0f, -0.48f, 0.0f, 0.16f, sw);
      float lh    = sd_seg(x, y, -0.26f, -0.08f, 0.0f, 0.18f, sw);
      float rh    = sd_seg(x, y,  0.26f, -0.08f, 0.0f, 0.18f, sw);
      float arr   = sd_min(shaft, sd_min(lh, rh));
      float trayB = sd_seg(x, y, -0.46f, 0.46f, 0.46f, 0.46f, sw);
      float trayL = sd_seg(x, y, -0.46f, 0.24f, -0.46f, 0.46f, sw);
      float trayR = sd_seg(x, y,  0.46f, 0.24f,  0.46f, 0.46f, sw);
      float tray  = sd_min(trayB, sd_min(trayL, trayR));
      d = tray;
      if (arr < d) { d = arr; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_PERSONALIZE: {
      /* Palette ring + 3 color swatches */
      float ring = sd_ring(x, y, 0.0f, 0.0f, 0.46f, sw);
      float c1 = sd_circle(x, y, -0.18f, -0.16f, sw * 1.45f);
      float c2 = sd_circle(x, y,  0.18f, -0.16f, sw * 1.45f);
      float c3 = sd_circle(x, y,  0.00f,  0.20f, sw * 1.45f);
      d = sd_min(ring, sd_min(c1, c2));
      if (c3 < d) { d = c3; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_CUSTOMIZE: {
      /* 3 horizontal equalizer tracks + slider knobs */
      float l1 = sd_seg(x, y, -0.48f, -0.34f, 0.48f, -0.34f, sw * 0.85f);
      float l2 = sd_seg(x, y, -0.48f,  0.00f, 0.48f,  0.00f, sw * 0.85f);
      float l3 = sd_seg(x, y, -0.48f,  0.34f, 0.48f,  0.34f, sw * 0.85f);
      float k1 = is_carbon ? sd_rbox(x, y, -0.18f, -0.34f, 0.10f, 0.11f, 0.0f) : sd_circle(x, y, -0.18f, -0.34f, 0.11f);
      float k2 = is_carbon ? sd_rbox(x, y,  0.22f,  0.00f, 0.10f, 0.11f, 0.0f) : sd_circle(x, y,  0.22f,  0.00f, 0.11f);
      float k3 = is_carbon ? sd_rbox(x, y, -0.06f,  0.34f, 0.10f, 0.11f, 0.0f) : sd_circle(x, y, -0.06f,  0.34f, 0.11f);
      d = sd_min(sd_min(l1, l2), l3);
      float knobs = sd_min(sd_min(k1, k2), k3);
      if (knobs < d) { d = knobs; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_INFO: {
      float outer = is_carbon
                    ? sd_rbox_outline(x, y, 0.0f, 0.0f, 0.48f, 0.48f, 0.0f, sw)
                    : sd_ring(x, y, 0.0f, 0.0f, 0.50f, sw);
      float stem  = sd_seg(x, y, 0.0f, -0.04f, 0.0f, 0.30f, sw);
      float dot   = sd_circle(x, y, 0.0f, -0.25f, sw * 1.25f);
      d = sd_min(outer, stem);
      if (dot < d) { d = dot; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_ALERT: {
      /* Triangle warning outline + '!' */
      float e1 = sd_seg(x, y,  0.00f, -0.48f,  0.50f,  0.42f, sw);
      float e2 = sd_seg(x, y,  0.50f,  0.42f, -0.50f,  0.42f, sw);
      float e3 = sd_seg(x, y, -0.50f,  0.42f,  0.00f, -0.48f, sw);
      float tri = sd_min(e1, sd_min(e2, e3));
      float bar = sd_seg(x, y, 0.0f, -0.18f, 0.0f, 0.12f, sw);
      float dot = sd_circle(x, y, 0.0f, 0.27f, sw * 1.2f);
      d = tri;
      float ex = sd_min(bar, dot);
      if (ex < d) { d = ex; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_CONFIRM: {
      /* Crisp checkmark inside optional frame */
      float outer = is_carbon
                    ? sd_rbox_outline(x, y, 0.0f, 0.0f, 0.48f, 0.48f, 0.0f, sw * 0.85f)
                    : sd_ring(x, y, 0.0f, 0.0f, 0.52f, sw * 0.85f);
      float c1 = sd_seg(x, y, -0.24f,  0.02f, -0.06f,  0.22f, sw * 1.15f);
      float c2 = sd_seg(x, y, -0.06f,  0.22f,  0.28f, -0.20f, sw * 1.15f);
      float chk = sd_min(c1, c2);
      d = outer;
      if (chk < d) { d = chk; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_UPDATE: {
      /* Circular refresh arc + arrowhead */
      float ring = sd_ring(x, y, 0.0f, 0.0f, 0.44f, sw);
      /* Open small gap top-right */
      if (x > 0.18f && y < -0.18f) ring = 10.0f;
      float h1 = sd_seg(x, y, 0.14f, -0.46f, 0.34f, -0.42f, sw);
      float h2 = sd_seg(x, y, 0.34f, -0.42f, 0.30f, -0.20f, sw);
      d = ring;
      float arr = sd_min(h1, h2);
      if (arr < d) { d = arr; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_AGREEMENT: {
      /* Document rectangle + 3 lines */
      float doc = sd_rbox_outline(x, y, 0.0f, 0.0f, 0.38f, 0.48f, is_carbon ? 0.0f : 0.06f, sw);
      float l1  = sd_seg(x, y, -0.20f, -0.20f, 0.20f, -0.20f, sw * 0.8f);
      float l2  = sd_seg(x, y, -0.20f,  0.00f, 0.20f,  0.00f, sw * 0.8f);
      float l3  = sd_seg(x, y, -0.20f,  0.20f, 0.08f,  0.20f, sw * 0.8f);
      d = sd_min(doc, sd_min(l2, l3));
      if (l1 < d) { d = l1; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_LICENSE: {
      /* Shield outline + center emblem */
      float t  = sd_seg(x, y, -0.40f, -0.42f,  0.40f, -0.42f, sw);
      float ls = sd_seg(x, y, -0.40f, -0.42f, -0.40f,  0.06f, sw);
      float rs = sd_seg(x, y,  0.40f, -0.42f,  0.40f,  0.06f, sw);
      float lb = sd_seg(x, y, -0.40f,  0.06f,  0.00f,  0.48f, sw);
      float rb = sd_seg(x, y,  0.40f,  0.06f,  0.00f,  0.48f, sw);
      float sh = sd_min(t, sd_min(sd_min(ls, rs), sd_min(lb, rb)));
      float c1 = sd_seg(x, y, -0.16f,  0.00f, -0.02f,  0.14f, sw);
      float c2 = sd_seg(x, y, -0.02f,  0.14f,  0.20f, -0.14f, sw);
      float chk = sd_min(c1, c2);
      d = sh;
      if (chk < d) { d = chk; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_DEFAULT: {
      /* Folder outline */
      float body = sd_rbox_outline(x, y, 0.0f, 0.08f, 0.48f, 0.34f, is_carbon ? 0.0f : 0.06f, sw);
      float tabT = sd_seg(x, y, -0.48f, -0.40f, -0.08f, -0.40f, sw);
      float tabL = sd_seg(x, y, -0.48f, -0.40f, -0.48f, -0.26f, sw);
      float tabR = sd_seg(x, y, -0.08f, -0.40f,  0.04f, -0.26f, sw);
      float tab  = sd_min(tabT, sd_min(tabL, tabR));
      d = body;
      if (tab < d) { d = tab; if (is_carbon) *accent_hit = 1; }
    } break;

    case AICO_NEXT: {
      if (is_carbon) {
        /* Crisp IBM Carbon right arrow '->' */
        float s1 = sd_seg(x, y, -0.46f, 0.0f, 0.42f, 0.0f, sw * 1.15f);
        float s2 = sd_seg(x, y,  0.08f, -0.34f, 0.44f, 0.0f, sw * 1.15f);
        float s3 = sd_seg(x, y,  0.08f,  0.34f, 0.44f, 0.0f, sw * 1.15f);
        d = sd_min(s1, sd_min(s2, s3));
      }
      else {
        /* Material chevron '>' */
        float s1 = sd_seg(x, y, -0.18f, -0.42f, 0.24f, 0.0f, sw * 1.25f);
        float s2 = sd_seg(x, y, -0.18f,  0.42f, 0.24f, 0.0f, sw * 1.25f);
        d = sd_min(s1, s2);
      }
    } break;

    case AICO_BACK: {
      if (is_carbon) {
        /* Crisp IBM Carbon left arrow '<-' */
        float s1 = sd_seg(x, y, -0.42f, 0.0f, 0.46f, 0.0f, sw * 1.15f);
        float s2 = sd_seg(x, y, -0.44f, 0.0f, -0.08f, -0.34f, sw * 1.15f);
        float s3 = sd_seg(x, y, -0.44f, 0.0f, -0.08f,  0.34f, sw * 1.15f);
        d = sd_min(s1, sd_min(s2, s3));
      }
      else {
        /* Material chevron '<' */
        float s1 = sd_seg(x, y, 0.18f, -0.42f, -0.24f, 0.0f, sw * 1.25f);
        float s2 = sd_seg(x, y, 0.18f,  0.42f, -0.24f, 0.0f, sw * 1.25f);
        d = sd_min(s1, s2);
      }
    } break;

    case AICO_MENU: {
      float m1 = sd_circle(x, y, 0.0f, -0.36f, sw * 1.6f);
      float m2 = sd_circle(x, y, 0.0f,  0.00f, sw * 1.6f);
      float m3 = sd_circle(x, y, 0.0f,  0.36f, sw * 1.6f);
      d = sd_min(m1, sd_min(m2, m3));
    } break;
  }

  return d;
}

/* Renders a crisp vector icon into `out` (PNGCANVAS). Returns 1 if rendered, 0 if unknown icon name. */
byte ani_render_vector_icon(PNGCANVAS * out, const char * imgname) {
  if (!out || !imgname || !imgname[0]) return 0;
  int id = ani_icon_id_from_name(imgname);
  if (id == AICO_NONE) return 0;

  byte is_nav = (id == AICO_NEXT || id == AICO_BACK || id == AICO_MENU) ? 1 : 0;
  int sz = is_nav ? 72 : 128;

  memset(out, 0, sizeof(PNGCANVAS));
  out->w = sz;
  out->h = sz;
  out->c = 4;
  out->s = sz * sz;
  out->r = (byte *) calloc((size_t) out->s, 1);
  out->g = (byte *) calloc((size_t) out->s, 1);
  out->b = (byte *) calloc((size_t) out->s, 1);
  out->a = (byte *) calloc((size_t) out->s, 1);
  if (!out->r || !out->g || !out->b || !out->a) {
    apng_close(out);
    return 0;
  }

  int pack = ani_effective_icon_pack(); /* 0=M3, 1=M2, 2=Carbon */
  byte is_carbon = (pack == 2) ? 1 : 0;

  /* Choose live theme + accent colors */
  color accent = acfg()->selectbg;
  color bg_col, rim_col, fg_col, hi_col;

  if (is_nav) {
    /* Navigation arrows/chevrons: pure crisp foreground (no outer box) */
    bg_col  = 0;
    rim_col = 0;
    fg_col  = (is_carbon && id == AICO_NEXT) ? acfg()->selectfg : acfg()->controlfg;
    hi_col  = fg_col;
  }
  else if (pack == 2) {
    /* IBM Design Icons: 0px Gray 90 architectural tile + 1px border + 2px Accent top bar + thin pictogram */
    bg_col  = acfg()->dialogbg;
    rim_col = acfg()->border;
    fg_col  = acfg()->winfg;
    hi_col  = ag_calculatealpha(accent, AG_COLOR_WHITE, 65); /* IBM Blue 50 highlight */
  }
  else if (pack == 1) {
    /* Material 2 Classic: Bold Accent-filled rounded square + crisp contrasting foreground */
    bg_col  = accent;
    rim_col = ag_calculatealpha(accent, acfg()->winbg, 60);
    fg_col  = acfg()->selectfg;
    hi_col  = fg_col;
  }
  else {
    /* Material 3 Expressive: Tonal Accent squircle container + vibrant Accent/FG glyph */
    bg_col  = ag_calculatealpha(acfg()->dialogbg, accent, 52);
    rim_col = ag_calculatealpha(acfg()->border, accent, 110);
    fg_col  = ag_calculatealpha(accent, acfg()->winfg, 80);
    hi_col  = fg_col;
  }

  /* Special semantic tint for @alert in Material 2/3 */
  if (!is_nav && id == AICO_ALERT && pack != 2) {
    color warn = ag_rgb(239, 83, 80);
    if (pack == 1) { bg_col = warn; fg_col = AG_COLOR_WHITE; }
    else { bg_col = ag_calculatealpha(acfg()->dialogbg, warn, 58); rim_col = warn; fg_col = ag_rgb(255, 138, 128); }
  }
  else if (!is_nav && id == AICO_CONFIRM && pack != 2) {
    color okc = ag_rgb(102, 187, 106);
    if (pack == 1) { bg_col = okc; fg_col = AG_COLOR_BLACK; }
    else { bg_col = ag_calculatealpha(acfg()->dialogbg, okc, 55); rim_col = okc; fg_col = ag_rgb(165, 214, 167); }
  }

  float aa = 2.2f / (float) sz;
  float stroke = is_carbon ? 0.052f : ((pack == 1) ? 0.072f : 0.064f);
  float box_r  = is_carbon ? 0.0f : ((pack == 1) ? 0.24f : 0.36f);

  int py, px;
  for (py = 0; py < sz; py++) {
    float ny = (((float) py + 0.5f) / (float) sz) * 2.0f - 1.0f;
    for (px = 0; px < sz; px++) {
      float nx = (((float) px + 0.5f) / (float) sz) * 2.0f - 1.0f;
      int idx = py * sz + px;

      float cr = 0, cg = 0, cb = 0, ca = 0;

      if (!is_nav) {
        /* Draw container badge */
        float bd = sd_rbox(nx, ny, 0.0f, 0.0f, 0.94f, 0.94f, box_r);
        float ba = sd_clamp(0.5f - bd / aa, 0.0f, 1.0f);
        if (ba > 0.001f) {
          color c = bg_col;
          /* 1px architectural border */
          float bdist = fabsf(bd);
          if (bdist < (is_carbon ? 0.035f : 0.025f)) {
            c = rim_col;
          }
          /* IBM Carbon 2px top Accent rail */
          if (is_carbon && ny < -0.84f && ny >= -0.95f) {
            c = accent;
          }
          cr = (float) ag_r(c);
          cg = (float) ag_g(c);
          cb = (float) ag_b(c);
          ca = ba;
        }
      }

      /* Draw foreground vector glyph */
      byte accent_hit = 0;
      float gd = ani_eval_glyph_sdf(id, nx * (is_nav ? 1.0f : 1.08f), ny * (is_nav ? 1.0f : 1.08f),
                                    stroke, is_carbon, &accent_hit);
      float ga = sd_clamp(0.5f - gd / aa, 0.0f, 1.0f);
      if (ga > 0.001f) {
        color gc = accent_hit ? hi_col : fg_col;
        float gr = (float) ag_r(gc), gg = (float) ag_g(gc), gb = (float) ag_b(gc);
        if (ca > 0.001f) {
          /* Alpha-over onto container */
          float out_a = ga + ca * (1.0f - ga);
          cr = (gr * ga + cr * ca * (1.0f - ga)) / out_a;
          cg = (gg * ga + cg * ca * (1.0f - ga)) / out_a;
          cb = (gb * ga + cb * ca * (1.0f - ga)) / out_a;
          ca = out_a;
        }
        else {
          cr = gr; cg = gg; cb = gb; ca = ga;
        }
      }

      if (ca > 0.001f) {
        out->r[idx] = (byte) sd_clamp(cr, 0.0f, 255.0f);
        out->g[idx] = (byte) sd_clamp(cg, 0.0f, 255.0f);
        out->b[idx] = (byte) sd_clamp(cb, 0.0f, 255.0f);
        out->a[idx] = (byte) sd_clamp(ca * 255.0f, 0.0f, 255.0f);
      }
    }
  }

  return 1;
}
