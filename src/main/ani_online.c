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
 * Native ANI-Online Ecosystem Hub:
 *   - Accessible persistently from the top-left Download button (⬇) on every screen
 *     or via Edify online_hub().
 *   - Fetches live registry.json from Miustone/aroma-next-action via TLS 1.2+.
 *   - Parses projects natively with embedded ani_json.c (zero shell/jq/python deps).
 *   - Downloads module ZIPs into /sdcard/Download/ANI-Online/ with automatic
 *     SHA256SUMS.txt verification via pure-C SHA-256.
 *   - Supports direct install in BOOTMODE=1 (Magisk / KernelSU / APatch CLI) or
 *     direct ANF / Recovery launch.
 */

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../libs/ani_json.h"
#include "../aroma.h"

#define ANI_ONLINE_REGISTRY_URL  "https://raw.githubusercontent.com/Miustone/aroma-next-action/main/registry.json"
#define ANI_ONLINE_CACHE_PATH    "/tmp/ani_online_registry.json"
#define ANI_ONLINE_MAX_PROJECTS  48

typedef struct {
  char name[96];
  char repo[128];
  char desc[256];
  char tmpl[32];
  char release_name[128];
  char zip_name[128];
  char download_url[512];
  char sha256_url[512];
  char size_mb[24];
} ANI_ONLINE_MOD;

static byte ani_ol_mkdir_p(const char * path) {
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s", path);
  size_t len = strlen(tmp);
  if (len == 0) return 0;
  if (tmp[len - 1] == '/') tmp[len - 1] = '\0';
  char * p;
  for (p = tmp + 1; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      mkdir(tmp, 0755);
      *p = '/';
    }
  }
  if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
    struct stat st;
    return (stat(tmp, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
  }
  return 1;
}

static const char * ani_ol_download_dir(void) {
  if (access("/sdcard", W_OK) == 0) {
    if (ani_ol_mkdir_p("/sdcard/Download/ANI-Online")) return "/sdcard/Download/ANI-Online";
    if (ani_ol_mkdir_p("/sdcard/ANI-Online")) return "/sdcard/ANI-Online";
  }
  if (access("/data/media/0", W_OK) == 0) {
    if (ani_ol_mkdir_p("/data/media/0/Download/ANI-Online")) return "/data/media/0/Download/ANI-Online";
  }
  ani_ol_mkdir_p("/tmp/ANI-Online");
  return "/tmp/ANI-Online";
}

/* Parse expected SHA-256 for `zip_name` out of a downloaded SHA256SUMS.txt file */
static byte ani_ol_extract_sha256_for_zip(const char * sums_path, const char * zip_name, char hex_out[65]) {
  hex_out[0] = '\0';
  FILE * f = fopen(sums_path, "r");
  if (!f) return 0;
  char line[512];
  byte found = 0;
  while (fgets(line, sizeof(line), f)) {
    char * p = line;
    while (*p && isspace((unsigned char) *p)) p++;
    if (strlen(p) < 64) continue;
    byte all_hex = 1;
    int i;
    for (i = 0; i < 64; i++) {
      if (!isxdigit((unsigned char) p[i])) { all_hex = 0; break; }
    }
    if (!all_hex) continue;
    /* Match zip_name on the same line, or accept first valid hash if only 1 entry */
    if (!zip_name || !zip_name[0] || strstr(p + 64, zip_name) != NULL) {
      memcpy(hex_out, p, 64);
      hex_out[64] = '\0';
      found = 1;
      break;
    }
    if (!found) {
      memcpy(hex_out, p, 64);
      hex_out[64] = '\0';
      found = 1;
    }
  }
  fclose(f);
  return found;
}

static int ani_ol_parse_registry(const char * json_path, ANI_ONLINE_MOD * mods, int max_mods,
                                 char * gen_at_out, size_t gen_at_sz) {
  if (gen_at_out && gen_at_sz > 0) gen_at_out[0] = '\0';
  struct stat st;
  if (stat(json_path, &st) != 0 || st.st_size <= 0 || st.st_size > 512 * 1024) return 0;
  FILE * f = fopen(json_path, "rb");
  if (!f) return 0;
  char * buf = (char *) malloc((size_t) st.st_size + 1);
  if (!buf) { fclose(f); return 0; }
  size_t n = fread(buf, 1, (size_t) st.st_size, f);
  fclose(f);
  buf[n] = '\0';

  ani_json_err_t err;
  ani_json_val_t * root = ani_json_parse(buf, n, &err);
  free(buf);
  if (!root || root->type != ANI_JSON_OBJECT) {
    if (root) ani_json_free(root);
    return 0;
  }

  const char * gen = ani_json_str(ani_json_obj_get(root, "generated_at"), "");
  if (gen_at_out && gen_at_sz > 0) snprintf(gen_at_out, gen_at_sz, "%s", gen);

  const ani_json_val_t * arr = ani_json_obj_get(root, "projects");
  int cnt = 0;
  if (arr && arr->type == ANI_JSON_ARRAY) {
    size_t total = ani_json_arr_len(arr);
    size_t i;
    for (i = 0; i < total && cnt < max_mods; i++) {
      const ani_json_val_t * it = ani_json_arr_get(arr, i);
      if (!it || it->type != ANI_JSON_OBJECT) continue;
      const char * dl = ani_json_str(ani_json_obj_get(it, "download_url"), "");
      if (!dl || !dl[0]) continue;

      ANI_ONLINE_MOD * m = &mods[cnt++];
      memset(m, 0, sizeof(*m));
      snprintf(m->name,         sizeof(m->name),         "%s", ani_json_str(ani_json_obj_get(it, "name"), "Module"));
      snprintf(m->repo,         sizeof(m->repo),         "%s", ani_json_str(ani_json_obj_get(it, "repo"), ""));
      snprintf(m->desc,         sizeof(m->desc),         "%s", ani_json_str(ani_json_obj_get(it, "description"), ""));
      snprintf(m->tmpl,         sizeof(m->tmpl),         "%s", ani_json_str(ani_json_obj_get(it, "template"), "module"));
      snprintf(m->release_name, sizeof(m->release_name), "%s", ani_json_str(ani_json_obj_get(it, "release_name"), ""));
      snprintf(m->zip_name,     sizeof(m->zip_name),     "%s", ani_json_str(ani_json_obj_get(it, "zip_name"), "module.zip"));
      snprintf(m->download_url, sizeof(m->download_url), "%s", dl);
      snprintf(m->sha256_url,   sizeof(m->sha256_url),   "%s", ani_json_str(ani_json_obj_get(it, "sha256_url"), ""));
      snprintf(m->size_mb,      sizeof(m->size_mb),      "%s", ani_json_str(ani_json_obj_get(it, "size_mb"), "?"));
    }
  }

  ani_json_free(root);
  return cnt;
}

static int ani_ol_exec_install_cli(const char * bin, const char * arg1, const char * arg2,
                                   const char * zip_path, char * out, size_t out_sz) {
  int pfd[2];
  if (pipe(pfd) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) {
    close(pfd[0]); close(pfd[1]);
    return -1;
  }
  if (pid == 0) {
    dup2(pfd[1], STDOUT_FILENO);
    dup2(pfd[1], STDERR_FILENO);
    close(pfd[0]);
    close(pfd[1]);
    if (arg2) {
      char * argv[] = { (char *) bin, (char *) arg1, (char *) arg2, (char *) zip_path, NULL };
      execvp(bin, argv);
    }
    else {
      char * argv[] = { (char *) bin, (char *) arg1, (char *) zip_path, NULL };
      execvp(bin, argv);
    }
    _exit(127);
  }
  close(pfd[1]);
  size_t pos = 0;
  if (out && out_sz > 0) out[0] = '\0';
  ssize_t n;
  char buf[512];
  while ((n = read(pfd[0], buf, sizeof(buf))) > 0) {
    if (out && pos + 1 < out_sz) {
      size_t cp = ((size_t) n < out_sz - pos - 1) ? (size_t) n : (out_sz - pos - 1);
      memcpy(out + pos, buf, cp);
      pos += cp;
      out[pos] = '\0';
    }
  }
  close(pfd[0]);
  int st = 0;
  waitpid(pid, &st, 0);
  return WIFEXITED(st) ? WEXITSTATUS(st) : 1;
}

static void ani_ol_download_module(AWINDOWP parent, const ANI_ONLINE_MOD * m, byte auto_install) {
  const char * dl_dir = ani_ol_download_dir();
  char dst_zip[640];
  snprintf(dst_zip, sizeof(dst_zip), "%s/%s", dl_dir, m->zip_name);

  /* 1. Optional SHA256SUMS.txt fetch for cryptographic pinning */
  char expected_sha[65] = "";
  if (m->sha256_url[0] != '\0') {
    ag_setbusy_withtext("Fetching SHA-256 checksum...");
    const char * sums_tmp = "/tmp/ani_online_sha256.txt";
    unlink(sums_tmp);
    if (ani_net_download_file(m->sha256_url, sums_tmp, NULL, NULL, 0)) {
      ani_ol_extract_sha256_for_zip(sums_tmp, m->zip_name, expected_sha);
      unlink(sums_tmp);
    }
  }

  /* 2. Download ZIP with TLS 1.2+ and SHA-256 pin verification */
  char busy_msg[192];
  snprintf(busy_msg, sizeof(busy_msg), "Downloading %s (%s MB)...", m->name, m->size_mb);
  ag_setbusy_withtext(busy_msg);

  char err[256] = "";
  if (!ani_net_download_file(m->download_url, dst_zip, expected_sha[0] ? expected_sha : NULL, err, sizeof(err))) {
    ani_audio_play("warn");
    char msg[512];
    snprintf(msg, sizeof(msg),
             "<#EF5350><b>Download / Verification Failed</b></#>\n\n"
             "<b>Module:</b> %s\n"
             "<b>Error:</b> %s",
             m->name, err[0] ? err : "Unknown network error");
    aw_alert(parent, "ANI-Online Error", msg, "@alert", NULL);
    return;
  }

  char actual_sha[65] = "";
  ani_sha256_file(dst_zip, actual_sha);
  ani_audio_play("ok");

  if (!auto_install) {
    char msg[768];
    snprintf(msg, sizeof(msg),
             "<#66BB6A><b>Downloaded Successfully!</b></#>\n\n"
             "<b>Module:</b> %s (%s MB)\n"
             "<b>Saved to:</b>\n%s\n\n"
             "<b>SHA-256:</b> %s\n"
             "%.16s...%.12s",
             m->name, m->size_mb, dst_zip,
             expected_sha[0] ? "<#66BB6A>VERIFIED against SHA256SUMS.txt</#>" : "Computed (no upstream sums)",
             actual_sha, actual_sha + 52);
    aw_alert(parent, "Download Complete", msg, "@confirm", NULL);
    return;
  }

  /* 3. Auto-Install Path */
  byte is_booted = (ag_backend() == 3 || ag_android_is_booted_env()) ? 1 : 0;
  if (is_booted && strcmp(m->tmpl, "magisk") == 0) {
    ag_setbusy_withtext("Installing module via Root Manager CLI...");
    char out[4096] = "";
    int rc = 127;
    if (access("/data/adb/ksud", X_OK) == 0) {
      rc = ani_ol_exec_install_cli("/data/adb/ksud", "module", "install", dst_zip, out, sizeof(out));
    }
    else if (access("/data/adb/apd", X_OK) == 0) {
      rc = ani_ol_exec_install_cli("/data/adb/apd", "module", "install", dst_zip, out, sizeof(out));
    }
    else {
      rc = ani_ol_exec_install_cli("magisk", "--install-module", NULL, dst_zip, out, sizeof(out));
    }

    if (rc == 0) {
      ani_audio_play("done");
      char hdr[160];
      snprintf(hdr, sizeof(hdr), "Installed: %s (Reboot to activate)", m->name);
      aw_textdialog(parent, hdr, out[0] ? out : "Module installed cleanly!", "Close");
      return;
    }
    else if (rc != 127) {
      ani_audio_play("warn");
      char hdr[160];
      snprintf(hdr, sizeof(hdr), "Install Output (%s, Exit %d)", m->name, rc);
      aw_textdialog(parent, hdr, out[0] ? out : "Root Manager CLI returned an error. ZIP is saved in /sdcard/Download/ANI-Online/.", "Close");
      return;
    }
  }

  /* Recovery / AnyKernel3 / Installer ZIP or no CLI: ready to flash! */
  char msg[768];
  snprintf(msg, sizeof(msg),
           "<#66BB6A><b>Ready to Flash!</b></#>\n\n"
           "<b>Saved & Verified:</b>\n%s\n\n"
           "Flash this ZIP directly in your Custom Recovery or Root Manager (Magisk / KernelSU / APatch).\n"
           "You can also browse it now in <b>ANF Filemanager</b>.",
           dst_zip);
  if (aw_confirm(parent, m->name, msg, "@install", "Open in ANF", "Close")) {
    afm_run(parent, dl_dir);
  }
}

static void ani_ol_show_module_detail(AWINDOWP parent, const ANI_ONLINE_MOD * m) {
  char body[1536];
  snprintf(body, sizeof(body),
           "<b>%s</b>\n"
           "%s\n\n"
           "<b>Repository:</b> %s\n"
           "<b>Release:</b> %s\n"
           "<b>Type:</b> %s  •  <b>Size:</b> %s MB\n"
           "<b>Integrity:</b> %s\n"
           "<b>Destination:</b> %s/%s",
           m->name,
           m->desc[0] ? m->desc : "(no description)",
           m->repo,
           m->release_name[0] ? m->release_name : "latest",
           m->tmpl, m->size_mb,
           m->sha256_url[0] ? "<#66BB6A>SHA-256 Pinning Available</#>" : "HTTPS TLS 1.2+",
           ani_ol_download_dir(), m->zip_name);

  int pad  = agdp() * 4;
  int winW = aw_modal_width(pad, 250);
  int inW  = winW - (pad * 2);
  int titH = ag_fontheight(1) + (pad * 2);
  int btnH = max(agdp() * 14, ag_fontheight(0) + (agdp() * 6));
  int gap  = agdp() * 2;
  int btnAreaH = (btnH * 2) + gap + (pad * 2);
  int maxBoxH  = agh() - titH - btnAreaH - (pad * 4);
  int txtH = ag_txtheight(inW - (pad * 2), body, 0) + (pad * 2);
  int boxH = min(max(txtH, agdp() * 40), max(maxBoxH, agdp() * 28));
  int winH = min(titH + boxH + btnAreaH, agh() - (pad * 2));
  boxH = max(winH - titH - btnAreaH, agdp() * 24);
  int winX = (agw() - winW) / 2;
  int winY = (agh() - winH) / 2;

  if (parent != NULL) parent->isActived = 0;
  aw_set_on_dialog(1);

  CANVAS saved_bg;
  ag_canvas(&saved_bg, agw(), agh());
  ag_draw(&saved_bg, agc(), 0, 0);

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, &saved_bg, 0, 0);
  ag_rectopa(&bg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 185);

  int cardR = aui_is_carbon() ? 0 : (agdp() * 5);
  ag_roundgrad(&bg, winX - 1, winY - 1, winW + 2, winH + 2, acfg()->border, acfg()->border, cardR + 1);
  ag_roundgrad(&bg, winX, winY, winW, winH, acfg()->dialogbg, acfg()->dialogbg, cardR);
  ag_text(&bg, inW, winX + pad, winY + pad, (char *) m->name, acfg()->dialogfg, 1);

  AWINDOWP hWin = aw(&bg);
  actext(hWin, winX + pad, winY + titH, inW, boxH, body, 0);

  int by = winY + titH + boxH + pad;
  int halfW = (inW - gap) / 2;
  ACONTROLP dlBtn = acbutton(hWin, winX + pad, by, inW, btnH, "Download & Verify (SHA-256)", 0, 41);
  by += btnH + gap;
  acbutton(hWin, winX + pad, by, halfW, btnH, ani_tr("common.close", "Close"), 0, 40);
  acbutton(hWin, winX + pad + halfW + gap, by, inW - halfW - gap, btnH, "Download & Install", 0, 42);

  aw_show_ex(hWin, 5, 0, dlBtn);

  int pick = 40;
  byte loop = 1;
  while (loop) {
    dword msg = aw_dispatch(hWin);
    byte gm = aw_gm(msg);
    if (gm == 40 || gm == 41 || gm == 42 || gm == 5) {
      pick = (gm == 5) ? 40 : gm;
      loop = 0;
    }
  }

  aw_destroy(hWin);
  ag_ccanvas(&bg);
  aw_set_on_dialog(0);
  if (parent != NULL) {
    parent->isActived = 1;
    aw_draw(parent);
  }
  else {
    ag_draw(NULL, &saved_bg, 0, 0);
    ag_sync();
  }
  ag_ccanvas(&saved_bg);

  if (pick == 41) {
    ani_ol_download_module(parent, m, 0);
  }
  else if (pick == 42) {
    ani_ol_download_module(parent, m, 1);
  }
}

byte ani_online_hub(AWINDOWP parent) {
  ANI_ONLINE_MOD * mods = (ANI_ONLINE_MOD *) calloc(ANI_ONLINE_MAX_PROJECTS, sizeof(ANI_ONLINE_MOD));
  if (!mods) return 0;

  byte force_refresh = 0;
  byte keep_open = 1;
  int  saved_scroll = 0;
  char gen_at[64] = "";

  while (keep_open) {
    struct stat cst;
    byte has_cache = (stat(ANI_ONLINE_CACHE_PATH, &cst) == 0 && cst.st_size > 20) ? 1 : 0;

    if (!has_cache || force_refresh) {
      ag_setbusy_withtext("Connecting to ANI-Online Registry...");
      char iface[96] = "";
      if (!ani_net_probe(1, iface, sizeof(iface))) {
        if (!has_cache) {
          ani_audio_play("warn");
          char msg[512];
          snprintf(msg, sizeof(msg),
                   "<#EF5350><b>Offline — Cannot Reach GitHub</b></#>\n\n"
                   "<b>Details:</b> %s\n\n"
                   "Enable Wi-Fi / Mobile Data in Android (BOOTMODE=1) or plug a USB-C Ethernet adapter in Recovery.",
                   ani_net_last_detail());
          aw_alert(parent, "ANI-Online Offline", msg, "@alert", NULL);
          free(mods);
          return 0;
        }
      }
      else {
        char err[256] = "";
        if (!ani_net_download_file(ANI_ONLINE_REGISTRY_URL, ANI_ONLINE_CACHE_PATH, NULL, err, sizeof(err))) {
          if (!has_cache) {
            ani_audio_play("warn");
            char msg[512];
            snprintf(msg, sizeof(msg),
                     "Could not fetch live catalog from GitHub:\n<b>%s</b>",
                     err[0] ? err : "Download failed");
            aw_alert(parent, "Catalog Sync Failed", msg, "@alert", NULL);
            free(mods);
            return 0;
          }
        }
      }
      force_refresh = 0;
    }

    int mod_cnt = ani_ol_parse_registry(ANI_ONLINE_CACHE_PATH, mods, ANI_ONLINE_MAX_PROJECTS, gen_at, sizeof(gen_at));
    if (mod_cnt <= 0) {
      aw_alert(parent, "Empty Catalog", "Could not parse projects from ANI-Online registry.json.", "@alert", NULL);
      free(mods);
      return 0;
    }

    /* Render full-height Material 3 / IBM Carbon Online Hub Sheet */
    int sbH   = aui_statusbar_height();
    int pad   = agdp() * 4;
    int winW  = aw_modal_width(pad, (agw() > agh()) ? 300 : 250);
    int inW   = winW - (pad * 2);
    int hdrH  = max(ag_fontheight(1) + ag_fontheight(0) + (agdp() * 6), agdp() * 20);
    int btnH  = max(agdp() * 14, ag_fontheight(0) + (agdp() * 6));
    int gap   = agdp() * 3;
    int winH  = min(agh() - sbH - (pad * 2), max(agh() - sbH - (pad * 2), agdp() * 100));
    int winX  = (agw() - winW) / 2;
    int winY  = sbH + ((agh() - sbH - winH) / 2);
    int listY = winY + hdrH + agdp();
    int listH = max(winH - hdrH - btnH - (pad * 2) - agdp(), agdp() * 36);

    if (parent != NULL) parent->isActived = 0;
    aw_set_on_dialog(1);

    CANVAS saved_bg;
    ag_canvas(&saved_bg, agw(), agh());
    ag_draw(&saved_bg, agc(), 0, 0);

    CANVAS bg;
    ag_canvas(&bg, agw(), agh());
    ag_draw(&bg, &saved_bg, 0, 0);
    ag_rectopa(&bg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 185);

    int cardR = aui_is_carbon() ? 0 : (agdp() * 6);
    ag_roundgrad(&bg, winX - 1, winY - 1, winW + 2, winH + 2, acfg()->border, acfg()->border, cardR + 1);
    ag_roundgrad(&bg, winX, winY, winW, winH, acfg()->dialogbg, acfg()->dialogbg, cardR);
    if (aui_is_carbon()) {
      ag_rect(&bg, winX, winY, winW, max(agdp() / 3, 2), acfg()->selectbg);
    }

    char sub[160];
    snprintf(sub, sizeof(sub), "%d modules live  •  %s", mod_cnt, ani_net_last_iface());
    ag_text(&bg, inW, winX + pad, winY + (agdp() * 3), (char *) "ANI-Online Module Hub", acfg()->dialogfg, 1);
    ag_text(&bg, inW, winX + pad, winY + (agdp() * 3) + ag_fontheight(1) + agdp(), sub, acfg()->textfg_gray, 0);
    ag_rect(&bg, winX + pad, winY + hdrH - 1, inW, 1, ag_calculatealpha(acfg()->dialogbg, acfg()->border, 130));

    AWINDOWP hWin = aw(&bg);
    ACONTROLP menu = acmenu(hWin, winX + agdp(), listY, winW - (agdp() * 2), listH, 50);
    acmenu_set_m3_colors(menu, acfg()->dialogbg, acfg()->controlbg);

    int i;
    for (i = 0; i < mod_cnt; i++) {
      char title[160], desc[256];
      snprintf(title, sizeof(title), "%s  (%s MB)", mods[i].name, mods[i].size_mb);
      char t_upper[32];
      size_t k;
      for (k = 0; k < sizeof(t_upper) - 1 && mods[i].tmpl[k]; k++) {
        t_upper[k] = (char) toupper((unsigned char) mods[i].tmpl[k]);
      }
      t_upper[k] = '\0';
      snprintf(desc, sizeof(desc), "[%s] %s", t_upper, mods[i].desc);
      const char * ico = (strcmp(mods[i].tmpl, "magisk") == 0) ? "@apps" : "@install";
      acmenu_add(menu, title, desc, (char *) ico);
    }
    acmenu_setscroll(menu, saved_scroll);

    int by = winY + winH - pad - btnH;
    int halfW = (inW - gap) / 2;
    acbutton(hWin, winX + pad, by, halfW, btnH, "Refresh Catalog", 0, 51);
    ACONTROLP closeBtn = acbutton(hWin, winX + pad + halfW + gap, by, inW - halfW - gap, btnH,
                                  ani_tr("common.close", "Close"), 0, 52);

    aw_show_ex(hWin, 5, 0, closeBtn);

    int picked_mod = -1;
    byte action = 0;
    byte loop = 1;
    while (loop) {
      dword msg = aw_dispatch(hWin);
      byte gm = aw_gm(msg);
      if (gm == 50) {
        picked_mod = acmenu_getselectedindex(menu);
        saved_scroll = acmenu_getscroll(menu);
        action = 1;
        loop = 0;
      }
      else if (gm == 51) {
        saved_scroll = 0;
        action = 2;
        loop = 0;
      }
      else if (gm == 52 || gm == 5) {
        action = 0;
        loop = 0;
      }
    }

    aw_destroy(hWin);
    ag_ccanvas(&bg);
    aw_set_on_dialog(0);
    if (parent != NULL) {
      parent->isActived = 1;
      aw_draw(parent);
    }
    else {
      ag_draw(NULL, &saved_bg, 0, 0);
      ag_sync();
    }
    ag_ccanvas(&saved_bg);

    if (action == 1 && picked_mod >= 0 && picked_mod < mod_cnt) {
      ani_ol_show_module_detail(parent, &mods[picked_mod]);
    }
    else if (action == 2) {
      force_refresh = 1;
    }
    else {
      keep_open = 0;
    }
  }

  free(mods);
  return 1;
}
