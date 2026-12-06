/*
 * Copyright (C) 2011 Ahmad Amarullah ( http://amarullz.com/ )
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
 * Descriptions:
 * -------------
 * AROMA Languages Handler:
 *   - 100% backwards-compatible classic key=value .lang loader
 *   - Modern UTF-8 .lang.json loader (via embedded ani_json DOM parser)
 *   - Built-in ANI/ANF UI localization via ani_tr(key, fallback)
 *   - External override support (/sdcard/ANI/langs/<code>.lang.json)
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "ani_json.h"
#include "../aroma.h"

AARRAYP        alang        = NULL;
static AARRAYP ani_ui_lang  = NULL;
static char    ani_lang_code[32] = "en";
static byte    ani_lang_rtl = 0;

void alang_release() {
  if (alang != NULL) {
    aarray_free(alang);
    alang = NULL;
  }
}

char * alang_get(char * key) {
  if (alang != NULL) {
    char * v = aarray_get(alang, key);
    if (v != NULL) return v;
  }
  if (ani_ui_lang != NULL) {
    return aarray_get(ani_ui_lang, key);
  }
  return NULL;
}

const char * ani_tr(const char * key, const char * fallback) {
  if (!key || !key[0]) return fallback ? fallback : "";
  if (alang != NULL) {
    char * v = aarray_get(alang, (char *) key);
    if (v && v[0]) return v;
  }
  if (ani_ui_lang != NULL) {
    char * v = aarray_get(ani_ui_lang, (char *) key);
    if (v && v[0]) return v;
  }
  return fallback ? fallback : key;
}

const char * ani_lang_current_code(void) {
  return ani_lang_code;
}

byte ani_lang_is_rtl(void) {
  return ani_lang_rtl;
}

char * alang_ams(const char * str) {
  char   c = 0;
  char  pc = 0;
  char * r = malloc(1);
  *r = 0;
  int   rl = 0;
  byte  state = 0;
  char key[256];
  int   kp = 0;
  byte tag_type = 0;

  while ((c = *str++)) {
    if (state == 0) {
      if ((c == '<') && (pc != '\\') && ((*str == '~') || (*str == '$'))) {
        tag_type  = (*str == '~') ? 0 : 1;
        state     = 1;
        kp        = 0;
        key[0]    = 0;
      }
      else if ((c == '<') && (pc == '\\') && ((*str == '~') || (*str == '$'))) {
        r[rl - 1] = c;
        r[rl]   = 0;
      }
      else {
        r = realloc(r, rl + 2);
        r[rl++] = c;
        r[rl]   = 0;
      }
    }
    else if (state == 1) {
      if ((c != '>') && (kp < 255)) {
        key[kp++] = c;
        key[kp]   = 0;
      }
      else if (tag_type == 0) {
        state = 0;
        char * lfound = alang_get(key + 1);
        if (lfound != NULL) {
          int addsz = (int) strlen(lfound);
          r = realloc(r, rl + addsz + 1);
          memcpy(r + rl, lfound, (size_t) addsz);
          rl += addsz;
          r[rl] = 0;
        }
        else {
          int addsz = (int) strlen(key + 1);
          r = realloc(r, rl + addsz + 1);
          memcpy(r + rl, key + 1, (size_t) addsz);
          rl += addsz;
          r[rl] = 0;
        }
      }
      else {
        state = 0;
        char * lfound = aui_getvar(key + 1);
        if (lfound != NULL) {
          int addsz = (int) strlen(lfound);
          r = realloc(r, rl + addsz + 1);
          memcpy(r + rl, lfound, (size_t) addsz);
          rl += addsz;
          r[rl] = 0;
          free(lfound);
        }
      }
    }
    pc = c;
  }

  return r;
}

static void ani_lang_populate_json_obj(AARRAYP dst, const ani_json_val_t * obj, const char * prefix) {
  if (!dst || !obj || obj->type != ANI_JSON_OBJECT) return;
  size_t n = ani_json_obj_len(obj);
  size_t i;
  for (i = 0; i < n; i++) {
    const char * k = ani_json_obj_key(obj, i);
    const ani_json_val_t * v = ani_json_obj_val(obj, i);
    if (!k || !v) continue;
    char fullk[192];
    if (prefix && prefix[0]) {
      snprintf(fullk, sizeof(fullk), "%s.%s", prefix, k);
    }
    else {
      snprintf(fullk, sizeof(fullk), "%s", k);
    }
    if (v->type == ANI_JSON_STRING && v->u.str.ptr) {
      aarray_set(dst, fullk, v->u.str.ptr);
    }
    else if (v->type == ANI_JSON_OBJECT) {
      ani_lang_populate_json_obj(dst, v, fullk);
    }
  }
}

static byte ani_lang_parse_buffer(AARRAYP dst, char * buf) {
  if (!dst || !buf) return 0;
  char * vuf = buf;
  if (strlen(vuf) > 3 &&
      (unsigned char) vuf[0] == 0xEF &&
      (unsigned char) vuf[1] == 0xBB &&
      (unsigned char) vuf[2] == 0xBF) {
    vuf += 3;
  }

  /* Detect JSON (.lang.json) vs classic key=value (.lang) */
  char * trim = vuf;
  while (*trim && isspace((unsigned char) *trim)) trim++;
  if (*trim == '{') {
    ani_json_err_t err;
    ani_json_val_t * root = ani_json_parse(trim, strlen(trim), &err);
    if (!root || root->type != ANI_JSON_OBJECT) {
      if (root) ani_json_free(root);
      return 0;
    }
    const ani_json_val_t * meta = ani_json_obj_get(root, "meta");
    if (meta && meta->type == ANI_JSON_OBJECT) {
      const char * code = ani_json_str(ani_json_obj_get(meta, "code"), NULL);
      if (code && code[0]) {
        snprintf(ani_lang_code, sizeof(ani_lang_code), "%s", code);
      }
      ani_lang_rtl = ani_json_bool(ani_json_obj_get(meta, "rtl"), 0) ? 1 : 0;
    }
    const ani_json_val_t * strings = ani_json_obj_get(root, "strings");
    if (strings && strings->type == ANI_JSON_OBJECT) {
      ani_lang_populate_json_obj(dst, strings, NULL);
    }
    else {
      ani_lang_populate_json_obj(dst, root, NULL);
    }
    ani_json_free(root);
    return 1;
  }

  /* Classic key=value .lang parser */
  byte state  = 0;
  char c      = 0;
  char pc     = 0;
  char * key  = NULL;
  char * val  = NULL;

  while ((c = *vuf)) {
    if (state == 0) {
      if (c == '#') {
        state = 1;
      }
      else if (!isspace((unsigned char) c)) {
        key   = vuf;
        state = 2;
      }
    }
    else if (state == 1) {
      if (c == '\n') state = 0;
    }
    else if (state == 2) {
      if (isspace((unsigned char) c) || (c == '=') || (c == '\n')) {
        *vuf = 0;
        if (c == '=') state = 3;
        else if (c == '\n') state = 0;
      }
    }
    else if (state == 3) {
      if (!isspace((unsigned char) c)) {
        val = vuf;
        state = 4;
        pc = c;
      }
      else if (c == '\n') {
        state = 0;
      }
    }
    else if (state == 4) {
      if (((c == '\n') && (pc != '\\')) || (*(vuf + 1) == 0)) {
        if ((c == '\n') && (pc != '\\')) {
          *vuf = 0;
        }
        int i, j = 0;
        int l = (int) strlen(val);
        for (i = 0; i < l; i++) {
          if ((val[i] == '\\') && (val[i + 1] == '\n')) continue;
          val[j++] = val[i];
        }
        val[j] = 0;
        aarray_set(dst, key, val);
        state = 0;
      }
      pc = c;
    }
    vuf++;
  }
  return 1;
}

static char * ani_lang_read_fs(const char * path) {
  struct stat st;
  if (!path || stat(path, &st) != 0 || st.st_size <= 0 || st.st_size > 262144) return NULL;
  FILE * f = fopen(path, "rb");
  if (!f) return NULL;
  char * buf = (char *) malloc((size_t) st.st_size + 1);
  if (!buf) {
    fclose(f);
    return NULL;
  }
  size_t n = fread(buf, 1, (size_t) st.st_size, f);
  fclose(f);
  buf[n] = '\0';
  return buf;
}

byte alang_load(char * z) {
  alang_release();
  alang = aarray_create();
  char * buf = aui_readfromzip(z);
  if (buf == NULL) {
    buf = ani_lang_read_fs(z);
  }
  if (buf == NULL) {
    return 0;
  }
  byte ok = ani_lang_parse_buffer(alang, buf);
  free(buf);
  return ok;
}

static void ani_lang_apply_std_texts(void) {
  const char * v;
  if ((v = ani_tr("common.ok", NULL))    && v[0]) snprintf(acfg()->text_ok,    sizeof(acfg()->text_ok),    "%s", v);
  if ((v = ani_tr("common.next", NULL))  && v[0]) snprintf(acfg()->text_next,  sizeof(acfg()->text_next),  "%s", v);
  if ((v = ani_tr("common.back", NULL))  && v[0]) snprintf(acfg()->text_back,  sizeof(acfg()->text_back),  "%s", v);
  if ((v = ani_tr("common.yes", NULL))   && v[0]) snprintf(acfg()->text_yes,   sizeof(acfg()->text_yes),   "%s", v);
  if ((v = ani_tr("common.no", NULL))    && v[0]) snprintf(acfg()->text_no,    sizeof(acfg()->text_no),    "%s", v);
  if ((v = ani_tr("menu.about", NULL))   && v[0]) snprintf(acfg()->text_about, sizeof(acfg()->text_about), "%s", v);
  if ((v = ani_tr("menu.quit", NULL))    && v[0]) snprintf(acfg()->text_quit,  sizeof(acfg()->text_quit),  "%s", v);
}

/* Load built-in or external UI language pack (e.g. "en", "de") */
byte ani_lang_load_pack(const char * code) {
  if (!code || !code[0]) code = "en";
  if (ani_ui_lang != NULL) {
    aarray_free(ani_ui_lang);
    ani_ui_lang = NULL;
  }
  ani_ui_lang = aarray_create();
  snprintf(ani_lang_code, sizeof(ani_lang_code), "%s", code);
  ani_lang_rtl = 0;

  char * buf = NULL;
  /* 1. External user language packs under /sdcard/ANI/langs/ */
  char ext[256];
  snprintf(ext, sizeof(ext), "/sdcard/ANI/langs/%s.lang.json", code);
  buf = ani_lang_read_fs(ext);
  if (!buf) {
    snprintf(ext, sizeof(ext), "/sdcard/ANI/langs/%s.lang", code);
    buf = ani_lang_read_fs(ext);
  }
  /* 2. Bundled language packs inside ZIP (langs/<code>.lang.json) */
  if (!buf) {
    char zpath[256];
    snprintf(zpath, sizeof(zpath), "%s/langs/%s.lang.json", AROMA_DIR, code);
    buf = aui_readfromzip(zpath);
  }
  if (!buf) {
    char zpath[256];
    snprintf(zpath, sizeof(zpath), "%s/langs/%s.lang", AROMA_DIR, code);
    buf = aui_readfromzip(zpath);
  }
  if (!buf) {
    return 0;
  }

  byte ok = ani_lang_parse_buffer(ani_ui_lang, buf);
  free(buf);
  if (ok) {
    ani_lang_apply_std_texts();
  }
  return ok;
}
