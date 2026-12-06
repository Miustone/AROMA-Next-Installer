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
 * Modern Live Installer Process:
 *   - 5-Phase Material 3 Timeline Stepper (Verify -> Backup -> Extract -> Patch -> Finish)
 *   - Live ETA, Elapsed Time & Real I/O Speed (/proc/<pid>/io + extracted files counter)
 *   - Collapsible Terminal Log (1-tap Focus View <-> Full Log during install)
 *   - Safe Abort with confirmation dialog & clean child termination
 *   - Built-in Zero-Write Dry-Run / Simulation Mode (ANI_DRY_RUN=1)
 */

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../../libs/minzip/Zip.h"
#include "../aroma.h"

#define AI_NUM_PHASES 5

static pthread_mutex_t ai_lock = PTHREAD_MUTEX_INITIALIZER;

static volatile byte  ai_run              = 0;
static volatile byte  ai_draw_paused      = 0;
static volatile byte  ai_abort_req        = 0;
static volatile byte  ai_aborted          = 0;
static volatile byte  ai_show_log         = 1;
static volatile pid_t ai_child_pid        = -1;

static int            ai_progani_pos      = 0;
static float          ai_progress_pos     = 0.0f;
static float          ai_progress_fract   = 0.0f;
static int            ai_progress_fract_n = 0;
static int            ai_progress_fract_c = 0;
static long           ai_progress_fract_l = 0;
static int            ai_progress_w       = 0;
static int            ai_phase_idx        = 0; /* 0..4 */
static byte           ai_dry_run          = 0;

static long long      ai_start_ms         = 0;
static unsigned long long ai_io_bytes     = 0;
static unsigned int   ai_files_extracted  = 0;
static double         ai_ema_rate_bps     = 0.0;
static long long      ai_last_io_ms       = 0;
static unsigned long long ai_last_io_bytes = 0;

/* Layout geometry */
static int            ai_card_x           = 0;
static int            ai_card_y           = 0;
static int            ai_card_w           = 0;
static int            ai_card_h           = 0;
static int            ai_log_x            = 0;
static int            ai_log_y            = 0;
static int            ai_log_w            = 0;
static int            ai_log_h            = 0;
static int            ai_prog_w           = 0;
static int            ai_prog_or          = 0;

static CANVAS       * ai_bg               = NULL;
static CANVAS       * ai_cv               = NULL;
static char           ai_progress_text[96];
static char           ai_progress_info[128];
static AWINDOWP       ai_win              = NULL;
static ACONTROLP      ai_buftxt           = NULL;
static int            ai_return_status    = 0;

static long long ai_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long long) ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

static byte ai_ci_has(const char * hay, const char * needle) {
  if (!hay || !needle || !needle[0]) return 0;
  size_t nlen = strlen(needle);
  const char * p;
  for (p = hay; *p; p++) {
    size_t k = 0;
    while (k < nlen && p[k] && tolower((unsigned char) p[k]) == tolower((unsigned char) needle[k])) {
      k++;
    }
    if (k == nlen) return 1;
  }
  return 0;
}

static void ai_infer_phase(const char * line) {
  if (!line || !line[0]) return;
  int next = ai_phase_idx;
  if (ai_ci_has(line, "finish") || ai_ci_has(line, "complete") || ai_ci_has(line, "finaliz") ||
      ai_ci_has(line, "cleanup") || ai_ci_has(line, "clean up") || ai_ci_has(line, "fertig") ||
      ai_ci_has(line, "done")) {
    next = 4;
  }
  else if (ai_ci_has(line, "patch") || ai_ci_has(line, "apply") || ai_ci_has(line, "config") ||
           ai_ci_has(line, "flash") || ai_ci_has(line, "chmod") || ai_ci_has(line, "symlink") ||
           ai_ci_has(line, "module") || ai_ci_has(line, "install")) {
    if (next < 3) next = 3;
  }
  else if (ai_ci_has(line, "extract") || ai_ci_has(line, "unpack") || ai_ci_has(line, "unzip") ||
           ai_ci_has(line, "copy") || ai_ci_has(line, "entpack")) {
    if (next < 2) next = 2;
  }
  else if (ai_ci_has(line, "backup") || ai_ci_has(line, "snapshot") || ai_ci_has(line, "dump")) {
    if (next < 1) next = 1;
  }
  else if (ai_ci_has(line, "verif") || ai_ci_has(line, "check") || ai_ci_has(line, "preflight") ||
           ai_ci_has(line, "sha256") || ai_ci_has(line, "mount")) {
    if (next < 0) next = 0;
  }
  if (next > ai_phase_idx) {
    ai_phase_idx = next;
  }
}

/* Reads cumulative read_bytes + write_bytes of child installer process from /proc/<pid>/io */
static unsigned long long ai_read_proc_io_bytes(pid_t pid) {
  if (pid <= 0) return 0;
  char path[64];
  snprintf(path, sizeof(path), "/proc/%d/io", (int) pid);
  FILE * f = fopen(path, "r");
  if (!f) return 0;
  char line[128];
  unsigned long long rb = 0, wb = 0, rchar = 0, wchar = 0;
  while (fgets(line, sizeof(line), f)) {
    if (strncmp(line, "read_bytes:", 11) == 0)  rb = strtoull(line + 11, NULL, 10);
    else if (strncmp(line, "write_bytes:", 12) == 0) wb = strtoull(line + 12, NULL, 10);
    else if (strncmp(line, "rchar:", 6) == 0) rchar = strtoull(line + 6, NULL, 10);
    else if (strncmp(line, "wchar:", 6) == 0) wchar = strtoull(line + 6, NULL, 10);
  }
  fclose(f);
  unsigned long long phys = rb + wb;
  return (phys > 0) ? phys : (rchar + wchar);
}

static void ai_format_duration(int secs, char * out, size_t out_sz) {
  if (secs < 0) secs = 0;
  int m = secs / 60;
  int s = secs % 60;
  snprintf(out, out_sz, "%d:%02d", m, s);
}

static void ai_format_rate(double bps, char * out, size_t out_sz) {
  if (bps >= 1024.0 * 1024.0) {
    snprintf(out, out_sz, "%.1f MB/s", bps / (1024.0 * 1024.0));
  }
  else if (bps >= 1024.0) {
    snprintf(out, out_sz, "%.0f KB/s", bps / 1024.0);
  }
  else if (bps > 1.0) {
    snprintf(out, out_sz, "%.0f B/s", bps);
  }
  else {
    snprintf(out, out_sz, "--");
  }
}

void ai_rebuildtxt(int cx, int cy, int cw, int ch) {
  char * buffer = NULL;
  struct stat st;

  if (stat(AROMA_INSTALL_TXT, &st) < 0) {
    return;
  }

  buffer = (char *) malloc((size_t) st.st_size + 1);
  if (buffer == NULL) {
    goto done;
  }

  FILE * f = fopen(AROMA_INSTALL_TXT, "rb");
  if (f == NULL) {
    goto done;
  }

  if (fread(buffer, 1, (size_t) st.st_size, f) != (size_t) st.st_size) {
    fclose(f);
    goto done;
  }

  buffer[st.st_size] = '\0';
  fclose(f);
done:
  actext_rebuild(
    ai_buftxt,
    cx, cy, cw, ch,
    ((buffer != NULL) ? buffer : ""),
    0, 1);
  free(buffer);
}

char * ai_fixlen(char * str, char * addstr) {
  int maxw = max(ai_prog_w - (ai_prog_or * 2) - ag_txtwidth(addstr, 0), agdp() * 40);
  int clen = ag_txtwidth(str, 0);

  if (clen < maxw) {
    return NULL;
  }

  int basepos = 0;
  int i = 0;
  char basestr[64];
  char allstr[128];
  memset(basestr, 0, sizeof(basestr));

  for (i = (int) strlen(str) - 1; i >= 0; i--) {
    if (str[i] == '/') {
      basepos = i - 2;
      snprintf(basestr, 63, "%s", &(str[i]));
      if (i > 0) {
        snprintf(allstr, 127, "/%c%c..%s", str[1], str[2], basestr);
      }
      else {
        snprintf(allstr, 127, "%s", basestr);
      }
      break;
    }
  }

  if (basepos > 50) basepos = 50;

  do {
    if (basepos <= 0) break;
    char dirstr[64];
    memset(dirstr, 0, sizeof(dirstr));
    memcpy(dirstr, str, (size_t) basepos);
    snprintf(allstr, 127, "%s..%s", dirstr, basestr);
    clen = ag_txtwidth(allstr, 0);
    basepos--;
  } while (clen >= maxw);

  return strdup(allstr);
}

void ai_actionsavelog(char * name) {
  (void) name;
}

void ai_dump_logs() {
  ani_log_show_save_dialog(ai_win);
}

static void ai_append_log_line(FILE * fpi, FILE * fp, const char * ui_line, const char * raw_line) {
  if (ui_line) {
    actext_appendtxt(ai_buftxt, (char *) ui_line);
    if (fpi) fprintf(fpi, "%s\n", ui_line);
  }
  if (fp && raw_line) {
    fprintf(fp, "%s\n", raw_line);
  }
}

/* Native Zero-Write Dry-Run Simulator: walks real ZIP entries, SHA-256, slot & module conflicts */
static int ai_run_dry_simulation(FILE * fp, FILE * fpi) {
  const char * zip_path = getArgv(1);

  pthread_mutex_lock(&ai_lock);
  ai_phase_idx = 0;
  ai_progress_pos = 0.05f;
  snprintf(ai_progress_text, sizeof(ai_progress_text), "Phase 1/5: Verifying Archive");
  snprintf(ai_progress_info, sizeof(ai_progress_info), "Computing SHA-256 checksum (Dry-Run)...");
  pthread_mutex_unlock(&ai_lock);

  ai_append_log_line(fpi, fp, "<#FFA726><b>[DRY-RUN SIMULATION MODE — 0 BYTES WRITTEN TO DEVICE]</b></#>",
                     "[DRY-RUN] Simulation started — zero writes will occur.");
  ai_append_log_line(fpi, fp, "<#selectbg_g><b>1. Verifying ZIP Integrity & SHA-256</b></#>",
                     "Phase 1: Verify");

  char sha[65] = "";
  if (ani_sha256_file(zip_path, sha)) {
    char line[160];
    snprintf(line, sizeof(line), "  SHA-256: %.16s...%.12s", sha, sha + 52);
    ai_append_log_line(fpi, fp, line, line);
  }
  if (ai_abort_req) return 130;

  ZipArchive za;
  byte zip_ok = (mzOpenZipArchive(zip_path, &za) == 0) ? 1 : 0;
  unsigned int total_entries = zip_ok ? mzZipEntryCount(&za) : 0;
  unsigned long long total_uncomp = 0;
  if (zip_ok) {
    unsigned int i;
    for (i = 0; i < total_entries; i++) {
      const ZipEntry * e = mzGetZipEntryAt(&za, i);
      if (e) total_uncomp += (unsigned long long) e->uncompLen;
    }
  }

  usleep(350000);
  if (ai_abort_req) { if (zip_ok) mzCloseZipArchive(&za); return 130; }

  /* Phase 2: Backup readiness */
  pthread_mutex_lock(&ai_lock);
  ai_phase_idx = 1;
  ai_progress_pos = 0.22f;
  snprintf(ai_progress_text, sizeof(ai_progress_text), "Phase 2/5: Partition Snapshot Check");
  snprintf(ai_progress_info, sizeof(ai_progress_info), "Checking active A/B slot & boot devices...");
  pthread_mutex_unlock(&ai_lock);

  ai_append_log_line(fpi, fp, "<#selectbg_g><b>2. Partition Safety Check (Simulated)</b></#>",
                     "Phase 2: Backup check");
  char slot[16] = "", root_mgr[64] = "";
  aui_get_slot_suffix(slot, sizeof(slot));
  ani_detect_root_manager(root_mgr, sizeof(root_mgr));
  char envline[200];
  snprintf(envline, sizeof(envline), "  Slot: %s  |  Root: %s  |  /data free: %lld MB",
           slot[0] ? slot : "single", root_mgr, ani_free_space_mb("/data"));
  ai_append_log_line(fpi, fp, envline, envline);
  usleep(400000);
  if (ai_abort_req) { if (zip_ok) mzCloseZipArchive(&za); return 130; }

  /* Phase 3: Simulated Extraction of real ZIP entries */
  pthread_mutex_lock(&ai_lock);
  ai_phase_idx = 2;
  ai_progress_pos = 0.32f;
  snprintf(ai_progress_text, sizeof(ai_progress_text), "Phase 3/5: Simulating Extraction");
  pthread_mutex_unlock(&ai_lock);

  ai_append_log_line(fpi, fp, "<#selectbg_g><b>3. Simulating Package Extraction</b></#>",
                     "Phase 3: Extract (dry-run)");
  if (zip_ok && total_entries > 0) {
    unsigned int step = max(total_entries / 24u, 1u);
    unsigned long long acc = 0;
    unsigned int i;
    for (i = 0; i < total_entries && !ai_abort_req; i++) {
      const ZipEntry * e = mzGetZipEntryAt(&za, i);
      if (!e) continue;
      acc += (unsigned long long) e->uncompLen;
      if ((i % step) == 0 || i + 1 == total_entries) {
        char ename[128];
        size_t n = (e->fileNameLen < sizeof(ename) - 1) ? e->fileNameLen : (sizeof(ename) - 1);
        memcpy(ename, e->fileName, n);
        ename[n] = '\0';

        pthread_mutex_lock(&ai_lock);
        ai_files_extracted = i + 1;
        ai_io_bytes = acc;
        ai_progress_pos = 0.32f + (0.43f * ((float)(i + 1) / (float) total_entries));
        snprintf(ai_progress_info, sizeof(ai_progress_info), "[DRY] %s", ename);
        pthread_mutex_unlock(&ai_lock);

        if (i < step * 10 || i + 1 == total_entries) {
          char lbuf[192];
          snprintf(lbuf, sizeof(lbuf), "  [dry-extract] %s (%u B)", ename, (unsigned) e->uncompLen);
          ai_append_log_line(fpi, fp, lbuf, lbuf);
        }
        usleep(55000);
      }
    }
    mzCloseZipArchive(&za);
    char sumline[160];
    snprintf(sumline, sizeof(sumline), "  Simulated %u archive entries (%.2f MB payload, 0 B written)",
             total_entries, (double) total_uncomp / (1024.0 * 1024.0));
    ai_append_log_line(fpi, fp, sumline, sumline);
  }
  else {
    if (zip_ok) mzCloseZipArchive(&za);
    usleep(350000);
  }
  if (ai_abort_req) return 130;

  /* Phase 4: Module Conflict & Patch Simulation */
  pthread_mutex_lock(&ai_lock);
  ai_phase_idx = 3;
  ai_progress_pos = 0.80f;
  snprintf(ai_progress_text, sizeof(ai_progress_text), "Phase 4/5: Module Conflict & Patch Audit");
  snprintf(ai_progress_info, sizeof(ai_progress_info), "Scanning /data/adb/modules for overlaps...");
  pthread_mutex_unlock(&ai_lock);

  ai_append_log_line(fpi, fp, "<#selectbg_g><b>4. Checking Root Module Overlaps & Config</b></#>",
                     "Phase 4: Patch & Module Conflict Check");
  char conf_buf[1024] = "";
  int conf_cnt = ani_scan_zip_module_conflicts(zip_path, conf_buf, sizeof(conf_buf));
  char cline[160];
  snprintf(cline, sizeof(cline), "  Module overlay conflicts detected: %d", conf_cnt);
  ai_append_log_line(fpi, fp, cline, cline);
  if (conf_cnt > 0 && conf_buf[0]) {
    ai_append_log_line(fpi, fp, conf_buf, conf_buf);
  }
  usleep(450000);
  if (ai_abort_req) return 130;

  /* Phase 5: Finish */
  pthread_mutex_lock(&ai_lock);
  ai_phase_idx = 4;
  ai_progress_pos = 1.0f;
  snprintf(ai_progress_text, sizeof(ai_progress_text), "Phase 5/5: Simulation Complete");
  snprintf(ai_progress_info, sizeof(ai_progress_info), "Dry-Run finished cleanly — no files modified.");
  pthread_mutex_unlock(&ai_lock);

  ai_append_log_line(fpi, fp, "<#66BB6A><b>5. Dry-Run Simulation Completed Safely (Status 0)</b></#>",
                     "Phase 5: Dry-Run Completed (0 writes)");
  usleep(250000);
  return 0;
}

static void * aroma_install_package(void * cookie) {
  (void) cookie;
  FILE * fp  = fopen(AROMA_INSTALL_LOG, "wb");
  FILE * fpi = fopen(AROMA_INSTALL_TXT, "wb");
  time_t rawtime;
  struct tm * timeinfo;
  time(&rawtime);
  timeinfo = localtime(&rawtime);
  if (fp) {
    fprintf(fp, AROMA_NAME " version " AROMA_VERSION "\n");
    fprintf(fp, "  " AROMA_COPY "\n\n");
    fprintf(fp, "ROM Name    : %s\n", acfg()->rom_name);
    fprintf(fp, "ROM Version : %s\n", acfg()->rom_version);
    fprintf(fp, "ROM Author  : %s\n", acfg()->rom_author);
    fprintf(fp, "Device      : %s\n", acfg()->rom_device);
    fprintf(fp, "Mode        : %s\n", ai_dry_run ? "DRY-RUN SIMULATION" : "STANDARD");
    fprintf(fp, "Start at    : %s\n\n", timeinfo ? asctime(timeinfo) : "");
  }

  int exit_rc = 0;

  if (ai_dry_run) {
    exit_rc = ai_run_dry_simulation(fp, fpi);
    ai_return_status = (exit_rc & 0xFF) << 8;
  }
  else {
    char binary[256];
    snprintf(binary, 255, "%s%s", AROMA_TMP, "/update-binary");
    int res = az_extract(AROMA_ORIB, binary);
    if (res == 0) {
      res = az_extract(AROMA_MAGISK_ORIB, binary);
    }

    if (res == 0) {
      ai_append_log_line(fpi, fp, "<#EF5350><b>Error: update-binary-installer not found in ZIP.</b></#>",
                         "Error: update-binary-installer missing");
      if (fp) fclose(fp);
      if (fpi) fclose(fpi);
      ai_return_status = (1 << 8);
      aw_post(aw_msg(15, 0, 0, 0));
      return NULL;
    }
    chmod(binary, 0755);

    int pipefd[2];
    if (pipe(pipefd) != 0) {
      if (fp) fclose(fp);
      if (fpi) fclose(fpi);
      ai_return_status = (1 << 8);
      aw_post(aw_msg(15, 0, 0, 0));
      return NULL;
    }

    char * argscmd[5];
    char   pipestr[12];
    snprintf(pipestr, sizeof(pipestr), "%d", pipefd[1]);
    argscmd[0] = binary;
    argscmd[1] = getArgv(0);
    argscmd[2] = pipestr;
    argscmd[3] = getArgv(1);
    argscmd[4] = NULL;

    /* Close ZIP to minimize memory during flash */
    az_close();

    pid_t pid = fork();
    if (pid == 0) {
      setenv("UPDATE_PACKAGE",  getArgv(1), 1);
      setenv("AROMA_TMP",       AROMA_TMP, 1);
      setenv("AROMA_DONE",      "1", 1);
      setenv("AROMA_VERSION",   AROMA_VERSION, 1);
      setenv("AROMA_BUILD",     AROMA_BUILD, 1);
      setenv("AROMA_BUILD_CN",  AROMA_BUILD_CN, 1);
      setenv("AROMA_NAME",      AROMA_NAME, 1);
      setenv("AROMA_COPY",      AROMA_COPY, 1);
      setenv("ANI_DRY_RUN",     ai_dry_run ? "1" : "0", 1);
      dup2(pipefd[1], STDOUT_FILENO);
      dup2(pipefd[1], STDERR_FILENO);
      close(pipefd[0]);
      execv(binary, argscmd);
      /* Fallback: if binary is a shell script without executable interpreter path, try system/recovery/ANI BusyBox sh */
      char * sh_args[6] = { (char *) "/system/bin/sh", binary, getArgv(0), pipestr, getArgv(1), NULL };
      execv("/system/bin/sh", sh_args);
      char * sbin_args[6] = { (char *) "/sbin/sh", binary, getArgv(0), pipestr, getArgv(1), NULL };
      execv("/sbin/sh", sbin_args);
      const char * ani_bb = getenv("ANI_BUSYBOX");
      if (ani_bb && ani_bb[0]) {
        char * bb_args[7] = { (char *) ani_bb, (char *) "sh", binary, getArgv(0), pipestr, getArgv(1), NULL };
        execv(ani_bb, bb_args);
      }
      _exit(127);
    }

    ai_child_pid = pid;
    close(pipefd[1]);

    pthread_mutex_lock(&ai_lock);
    snprintf(ai_progress_text, sizeof(ai_progress_text), "Installing...");
    pthread_mutex_unlock(&ai_lock);

    char buffer[1024];
    FILE * from_child = fdopen(pipefd[0], "r");
    while (from_child && fgets(buffer, sizeof(buffer), from_child) != NULL) {
      char * bufall  = strdup(buffer);
      char * command = strtok(buffer, " \n");

      if (command == NULL) {
        free(bufall);
        continue;
      }
      else if (strcmp(command, "phase") == 0) {
        /* Extended ANI Live-Phase command: phase <0..4> [label] */
        char * idx_s = strtok(NULL, " \n");
        char * lbl   = strtok(NULL, "\n");
        int pidx = idx_s ? atoi(idx_s) : ai_phase_idx;
        if (pidx < 0) pidx = 0;
        if (pidx >= AI_NUM_PHASES) pidx = AI_NUM_PHASES - 1;
        pthread_mutex_lock(&ai_lock);
        ai_phase_idx = pidx;
        if (lbl && lbl[0]) {
          snprintf(ai_progress_text, sizeof(ai_progress_text), "%s", ai_trim(lbl));
        }
        pthread_mutex_unlock(&ai_lock);
        if (fp) fprintf(fp, "[PHASE %d] %s\n", pidx + 1, (lbl && lbl[0]) ? ai_trim(lbl) : "");
      }
      else if (strcmp(command, "progress") == 0) {
        char * fraction_s = strtok(NULL, " \n");
        char * numfiles_s = strtok(NULL, " \n");
        float progsize = fraction_s ? strtof(fraction_s, NULL) : 0.0f;
        long  numf     = numfiles_s ? strtol(numfiles_s, NULL, 10) : 0;
        pthread_mutex_lock(&ai_lock);
        ai_progress_fract_n = (int) numf;
        ai_progress_fract_c = 0;
        ai_progress_fract_l = alib_tick();
        if (ai_progress_fract_n > 0) {
          ai_progress_fract = progsize / ai_progress_fract_n;
        }
        else if (ai_progress_fract_n < 0) {
          ai_progress_fract = progsize / abs(ai_progress_fract_n);
        }
        else {
          ai_progress_fract = 0.0f;
          ai_progress_pos   = progsize;
        }
        pthread_mutex_unlock(&ai_lock);
      }
      else if (strcmp(command, "set_progress") == 0) {
        char * fraction_s = strtok(NULL, " \n");
        float v = fraction_s ? strtof(fraction_s, NULL) : 0.0f;
        pthread_mutex_lock(&ai_lock);
        ai_progress_fract   = 0.0f;
        ai_progress_fract_n = 0;
        ai_progress_fract_c = 0;
        ai_progress_pos     = v;
        if (v >= 0.99f) ai_phase_idx = 4;
        pthread_mutex_unlock(&ai_lock);
      }
      else if (strcmp(command, "firmware") == 0) {
        fprintf(apipe(), "%s\n", ai_trim(bufall));
      }
      else if (strcmp(command, "ui_print") == 0) {
        char * str = strtok(NULL, "\n");
        if (str) {
          if (str[0] == '@') {
            char tmpbuf[256];
            snprintf(tmpbuf, 255, "<#selectbg_g><b>%s</b></#>", str + 1);
            actext_appendtxt(ai_buftxt, tmpbuf);
            if (fpi) fprintf(fpi, "%s\n", tmpbuf);
            char * t_trimmed = ai_trim(str + 1);
            pthread_mutex_lock(&ai_lock);
            snprintf(ai_progress_text, sizeof(ai_progress_text), "%s", t_trimmed);
            ai_infer_phase(t_trimmed);
            pthread_mutex_unlock(&ai_lock);
            if (fp) fprintf(fp, "%s\n", t_trimmed);
          }
          else {
            actext_appendtxt(ai_buftxt, str);
            if (fpi) fprintf(fpi, "%s\n", str);
            char * t_trimmed = ai_trim(str);
            pthread_mutex_lock(&ai_lock);
            snprintf(ai_progress_info, sizeof(ai_progress_info), "%s", t_trimmed);
            ai_infer_phase(t_trimmed);
            pthread_mutex_unlock(&ai_lock);
            if (fp) fprintf(fp, "  %s\n", t_trimmed);
          }
        }
      }
      else if (strcmp(command, "minzip:") == 0) {
        char * minzipcmd = strtok(NULL, "\"");
        if (minzipcmd) minzipcmd = ai_trim(minzipcmd);
        if (minzipcmd && strcmp(minzipcmd, "Extracted file") == 0) {
          char * filename = strtok(NULL, "\" \n");
          if (filename) {
            char * fstr = ai_fixlen(filename, (char *) "Extract:");
            pthread_mutex_lock(&ai_lock);
            if (ai_phase_idx < 2) ai_phase_idx = 2;
            ai_files_extracted++;
            if (fstr != NULL) {
              snprintf(ai_progress_info, sizeof(ai_progress_info), "<#selectbg_g>Extract:</#> %s", fstr);
              free(fstr);
            }
            else {
              snprintf(ai_progress_info, sizeof(ai_progress_info), "<#selectbg_g>Extract:</#> %s", filename);
            }
            if (ai_progress_fract_n > 0 && ai_progress_fract_c < ai_progress_fract_n) {
              ai_progress_fract_c++;
              ai_progress_pos += ai_progress_fract;
            }
            pthread_mutex_unlock(&ai_lock);
            if (fp) fprintf(fp, "    Extract: %s\n", filename);
          }
        }
      }
      else {
        char * str = ai_trim(bufall);
        if (fp) fprintf(fp, "    %s\n", str);
      }

      free(bufall);
    }

    if (from_child) fclose(from_child);
    ai_return_status = 0;
    if (pid > 0) {
      waitpid(pid, &ai_return_status, 0);
    }
    ai_child_pid = -1;

    if (ai_aborted) {
      exit_rc = 130;
    }
    else {
      exit_rc = WIFEXITED(ai_return_status) ? WEXITSTATUS(ai_return_status) : 1;
    }
    az_init(getArgv(1));
  }

  char endbuf[256];
  if (ai_aborted) {
    snprintf(endbuf, sizeof(endbuf), "Installation Aborted Safely by User (Status %d)", exit_rc);
    ai_append_log_line(fpi, fp, "<#FFA726><b>[ANI] Installation aborted safely by user.</b></#>", endbuf);
  }
  else if (exit_rc != 0) {
    snprintf(endbuf, sizeof(endbuf), "Installer Error (Status %d)", exit_rc);
  }
  else {
    pthread_mutex_lock(&ai_lock);
    ai_phase_idx = 4;
    ai_progress_pos = 1.0f;
    pthread_mutex_unlock(&ai_lock);
    snprintf(endbuf, sizeof(endbuf), ai_dry_run ? "Dry-Run Simulation Successful (Status 0)"
                                                : "Installer Successful (Status 0)");
  }

  time(&rawtime);
  timeinfo = localtime(&rawtime);
  if (fp) {
    fprintf(fp, "\n\n%s\n", endbuf);
    fprintf(fp, "\n\nEnd at : %s\n", timeinfo ? asctime(timeinfo) : "");
    fclose(fp);
  }

  if (ani_log_auto_save(exit_rc, 0)) {
    char logline[600];
    snprintf(logline, sizeof(logline), "\n[ANI] Log saved: %s\n", ani_log_last_path());
    if (fpi) fprintf(fpi, "%s", logline);
    actext_appendtxt(ai_buftxt, logline);
  }
  if (fpi) fclose(fpi);

  ani_audio_play((exit_rc == 0 && !ai_aborted) ? "done" : "warn");
  aw_post(aw_msg(15, 0, 0, 0));
  return NULL;
}

/* Draws the Material 3 5-Phase Timeline Card + Progress Track + Live Telemetry HUD */
static void ai_draw_phase_card(CANVAS * cv, int finished) {
  static const char * phase_labels[AI_NUM_PHASES] = {
    "Verify", "Backup", "Extract", "Patch", "Finish"
  };

  float prog;
  int phase;
  char title_txt[96], info_txt[128];
  unsigned int files_cnt;
  unsigned long long io_b;
  double rate_bps;

  pthread_mutex_lock(&ai_lock);
  prog      = ai_progress_pos;
  phase     = ai_phase_idx;
  files_cnt = ai_files_extracted;
  io_b      = ai_io_bytes;
  rate_bps  = ai_ema_rate_bps;
  snprintf(title_txt, sizeof(title_txt), "%s", ai_progress_text);
  snprintf(info_txt,  sizeof(info_txt),  "%s", ai_progress_info);
  pthread_mutex_unlock(&ai_lock);

  if (prog < 0.0f) prog = 0.0f;
  if (prog > 1.0f) prog = 1.0f;

  int x = ai_card_x, y = ai_card_y, w = ai_card_w, h = ai_card_h;
  int pad = agdp() * 3;
  int r   = agdp() * 4;

  /* Card background */
  ag_draw_ex(cv, ai_bg, x - 2, y - 2, x - 2, y - 2, w + 4, h + 4);
  ag_roundgrad(cv, x - 1, y - 1, w + 2, h + 2, acfg()->border, acfg()->border, r + 1);
  ag_roundgrad(cv, x, y, w, h, acfg()->dialogbg, acfg()->dialogbg, r);

  /* Row 1: Header + Mode Badge + Percent + Elapsed/ETA */
  int curY = y + pad;
  int inX  = x + pad;
  int inW  = w - (pad * 2);

  char pct_str[24];
  snprintf(pct_str, sizeof(pct_str), "%d%%", (int) roundf(prog * 100.0f));

  long long elapsed_ms = max(ai_now_ms() - ai_start_ms, 0LL);
  int el_s = (int)(elapsed_ms / 1000LL);
  char el_str[24], eta_str[48];
  ai_format_duration(el_s, el_str, sizeof(el_str));
  if (!finished && prog >= 0.06f && prog < 0.995f && elapsed_ms >= 500) {
    int rem_s = (int)(((double) elapsed_ms * (1.0 - (double) prog) / (double) prog) / 1000.0);
    char rem_buf[24];
    ai_format_duration(rem_s, rem_buf, sizeof(rem_buf));
    snprintf(eta_str, sizeof(eta_str), "%s  •  ETA %s", el_str, rem_buf);
  }
  else {
    snprintf(eta_str, sizeof(eta_str), "%s", el_str);
  }

  /* Left badge / title */
  if (ai_aborted) {
    const char * btxt = "ABORTED";
    int bw = ag_txtwidth(btxt, 0) + (agdp() * 5);
    int bh = ag_fontheight(0) + (agdp() * 2);
    ag_roundgrad(cv, inX, curY, bw, bh, ag_rgb(239, 83, 80), ag_rgb(239, 83, 80), bh / 2);
    ag_text(cv, bw, inX + (agdp() * 2) + (agdp() / 2), curY + agdp(), (char *) btxt, AG_COLOR_WHITE, 0);
  }
  else if (ai_dry_run) {
    const char * btxt = "DRY-RUN SIMULATION";
    int bw = ag_txtwidth(btxt, 0) + (agdp() * 5);
    int bh = ag_fontheight(0) + (agdp() * 2);
    ag_roundgrad(cv, inX, curY, bw, bh, ag_rgb(245, 158, 11), ag_rgb(245, 158, 11), bh / 2);
    ag_text(cv, bw, inX + (agdp() * 2) + (agdp() / 2), curY + agdp(), (char *) btxt, AG_COLOR_BLACK, 0);
  }
  else {
    ag_text(cv, inW / 2, inX, curY, title_txt, acfg()->dialogfg, 0);
  }

  /* Right: Percentage + ETA */
  char right_hdr[80];
  snprintf(right_hdr, sizeof(right_hdr), "%s  •  %s", pct_str, eta_str);
  int rhw = ag_txtwidth(right_hdr, 0);
  ag_text(cv, rhw + agdp(), inX + inW - rhw, curY, right_hdr, acfg()->selectbg, 0);

  curY += ag_fontheight(0) + (agdp() * 3);

  /* Row 2: 5-Phase Horizontal Timeline Stepper */
  int dotD = agdp() * 6;
  int dotR = dotD / 2;
  int stepSpan = (inW - (agdp() * 14)) / (AI_NUM_PHASES - 1);
  int startCX  = inX + (agdp() * 7);
  int lineY    = curY + dotR;
  int lineH    = max(agdp() / 2, 2);

  /* Connectors */
  int i;
  for (i = 0; i < AI_NUM_PHASES - 1; i++) {
    int x1 = startCX + i * stepSpan + dotR;
    int x2 = startCX + (i + 1) * stepSpan - dotR;
    color lc = (i < phase) ? acfg()->selectbg : acfg()->border;
    if (x2 > x1) {
      ag_rect(cv, x1, lineY - (lineH / 2), x2 - x1, lineH, lc);
    }
  }

  /* Phase nodes + labels */
  int lblY = curY + dotD + agdp();
  for (i = 0; i < AI_NUM_PHASES; i++) {
    int cx = startCX + i * stepSpan;
    int dx = cx - dotR;
    if (i < phase || (finished && !ai_aborted && i == phase)) {
      /* Completed node */
      ag_roundgrad(cv, dx, curY, dotD, dotD, acfg()->selectbg, acfg()->selectbg, dotR);
      int inner = max(dotD / 3, 4);
      ag_roundgrad(cv, cx - inner / 2, lineY - inner / 2, inner, inner, acfg()->selectfg, acfg()->selectfg, inner / 2);
    }
    else if (i == phase) {
      /* Active node: double accent ring */
      ag_roundgrad(cv, dx - 2, curY - 2, dotD + 4, dotD + 4, acfg()->selectbg, acfg()->selectbg, dotR + 2);
      ag_roundgrad(cv, dx + 1, curY + 1, dotD - 2, dotD - 2, acfg()->dialogbg, acfg()->dialogbg, max(dotR - 1, 1));
      int core = max(dotD / 2, 4);
      ag_roundgrad(cv, cx - core / 2, lineY - core / 2, core, core, acfg()->selectbg, acfg()->selectbg, core / 2);
    }
    else {
      /* Pending node */
      ag_roundgrad(cv, dx, curY, dotD, dotD, acfg()->border, acfg()->border, dotR);
      ag_roundgrad(cv, dx + 2, curY + 2, dotD - 4, dotD - 4, acfg()->controlbg, acfg()->controlbg, max(dotR - 2, 1));
    }

    int lw = ag_txtwidth(phase_labels[i], 0);
    int lx = cx - (lw / 2);
    if (lx < inX) lx = inX;
    if (lx + lw > inX + inW) lx = inX + inW - lw;
    color lcol = (i <= phase) ? acfg()->dialogfg : acfg()->textfg_gray;
    ag_text(cv, lw + agdp(), lx, lblY, (char *) phase_labels[i], lcol, 0);
  }

  curY = lblY + ag_fontheight(0) + (agdp() * 3);

  /* Row 3: Sleek Material 3 Pill Progress Bar */
  int barH = max(agdp() * 4, 10);
  int barR = barH / 2;
  ag_roundgrad(cv, inX, curY, inW, barH, acfg()->controlbg, acfg()->controlbg, barR);
  int targetW = (int) roundf((float) inW * prog);
  if (ai_progress_w < targetW) {
    int diff = (int) ceil((targetW - ai_progress_w) * 0.22);
    ai_progress_w = min(ai_progress_w + max(diff, 1), targetW);
  }
  else if (ai_progress_w > targetW) {
    ai_progress_w = targetW;
  }
  if (ai_progress_w > 0) {
    int fw = max(ai_progress_w, barH);
    if (fw > inW) fw = inW;
    color fillCol = ai_aborted ? ag_rgb(239, 83, 80) : acfg()->selectbg;
    ag_roundgrad(cv, inX, curY, fw, barH, fillCol, fillCol, barR);
    /* Subtle animated shimmer highlight inside filled track while active */
    if (!finished && fw > barH * 2) {
      int sw = max(fw / 4, agdp() * 12);
      int sx = inX + ((ai_progani_pos * (fw + sw)) / 48) - sw;
      int clipL = max(sx, inX + 2);
      int clipR = min(sx + sw, inX + fw - 2);
      if (clipR > clipL + 4) {
        color hi = ag_calculatealpha(fillCol, AG_COLOR_WHITE, 70);
        ag_roundgrad(cv, clipL, curY + 1, clipR - clipL, max(barH - 2, 2), hi, hi, max(barR - 1, 1));
      }
    }
  }

  curY += barH + (agdp() * 2);

  /* Row 4: Active Action Info (left) + Live I/O Throughput & Files (right) */
  char rate_s[32], stat_s[80];
  ai_format_rate(rate_bps, rate_s, sizeof(rate_s));
  if (files_cnt > 0 && io_b > 0) {
    snprintf(stat_s, sizeof(stat_s), "%s  •  %u files", rate_s, files_cnt);
  }
  else if (io_b > 0) {
    snprintf(stat_s, sizeof(stat_s), "%s  •  %.1f MB", rate_s, (double) io_b / (1024.0 * 1024.0));
  }
  else if (files_cnt > 0) {
    snprintf(stat_s, sizeof(stat_s), "%u files", files_cnt);
  }
  else {
    snprintf(stat_s, sizeof(stat_s), ai_dry_run ? "0 B written" : "Active");
  }
  int sw = ag_txtwidth(stat_s, 0);
  int infoW = max(inW - sw - (agdp() * 4), agdp() * 24);
  ag_texts(cv, infoW, inX, curY, info_txt[0] ? info_txt : title_txt, acfg()->textfg_gray, 0);
  ag_text(cv, sw + agdp(), inX + inW - sw, curY, stat_s, acfg()->dialogfg, 0);

  /* If Terminal Log is collapsed during install, draw calm Focus View Card in log region */
  if (!ai_show_log && !finished && ai_log_h > agdp() * 18) {
    int fx = ai_card_x;
    int fy = ai_log_y;
    int fw = ai_card_w;
    int fh = ai_log_h;
    ag_draw_ex(cv, ai_bg, fx - 2, fy - 2, fx - 2, fy - 2, fw + 4, fh + 4);
    ag_roundgrad(cv, fx - 1, fy - 1, fw + 2, fh + 2, acfg()->border, acfg()->border, r + 1);
    ag_roundgrad(cv, fx, fy, fw, fh, acfg()->dialogbg, acfg()->dialogbg, r);

    int midY = fy + (fh / 2) - ag_fontheight(1) - (agdp() * 3);
    char bigline[96];
    snprintf(bigline, sizeof(bigline), "%s  (%s)", phase_labels[phase], pct_str);
    int bw = ag_txtwidth(bigline, 1);
    ag_text(cv, min(fw - pad * 2, bw + agdp()), fx + max((fw - bw) / 2, pad), midY, bigline, acfg()->selectbg, 1);

    int subY = midY + ag_fontheight(1) + (agdp() * 3);
    int tw = ag_txtwidth(title_txt, 0);
    ag_text(cv, min(fw - pad * 2, tw + agdp()), fx + max((fw - tw) / 2, pad), subY, title_txt, acfg()->dialogfg, 0);

    const char * hint = "Terminal log collapsed — tap Show Log below to inspect live output";
    int hw = ag_txtwidth(hint, 0);
    ag_text(cv, min(fw - pad * 2, hw + agdp()), fx + max((fw - hw) / 2, pad),
            subY + ag_fontheight(0) + (agdp() * 4), (char *) hint, acfg()->textfg_gray, 0);
  }
}

static void * ac_progressthread(void * cookie) {
  (void) cookie;
  while (ai_run) {
    /* Time-based progress interpolation */
    pthread_mutex_lock(&ai_lock);
    if (ai_progress_fract_n < 0) {
      long curtick  = alib_tick();
      long tickdiff = curtick - ai_progress_fract_l;
      if (tickdiff > 0) {
        long diffms          = tickdiff * 10;
        ai_progress_fract_l  = curtick;
        ai_progress_fract_n += (int) diffms;
        if (ai_progress_fract_n >= 0) {
          diffms -= ai_progress_fract_n;
          ai_progress_fract_n = 0;
        }
        ai_progress_pos += ai_progress_fract * (float) diffms;
      }
    }
    if (ai_progress_pos > 1.0f) ai_progress_pos = 1.0f;
    if (ai_progress_pos < 0.0f) ai_progress_pos = 0.0f;

    /* Sample live I/O throughput every ~300ms */
    long long now = ai_now_ms();
    if (now - ai_last_io_ms >= 300) {
      if (!ai_dry_run && ai_child_pid > 0) {
        unsigned long long cur_b = ai_read_proc_io_bytes(ai_child_pid);
        if (cur_b > ai_io_bytes) ai_io_bytes = cur_b;
      }
      double dt_s = (double)(now - ai_last_io_ms) / 1000.0;
      if (dt_s > 0.05 && ai_io_bytes >= ai_last_io_bytes) {
        double inst = (double)(ai_io_bytes - ai_last_io_bytes) / dt_s;
        ai_ema_rate_bps = (ai_ema_rate_bps <= 1.0) ? inst : (ai_ema_rate_bps * 0.65 + inst * 0.35);
      }
      ai_last_io_bytes = ai_io_bytes;
      ai_last_io_ms    = now;
    }
    pthread_mutex_unlock(&ai_lock);

    if (++ai_progani_pos > 48) {
      ai_progani_pos = 0;
    }

    if (!ai_draw_paused) {
      ai_draw_phase_card(ai_cv, 0);
      aw_draw(ai_win);
    }
    usleep(22000); /* Smooth ~45 FPS with minimal CPU usage */
  }
  return NULL;
}

int aroma_start_install(
  CANVAS * bg,
  int cx, int cy, int cw, int ch,
  int px, int py, int pw, int ph,
  CANVAS * cvf, int imgY, int chkFY, int chkFH
) {
  ai_bg = bg;
  ai_dry_run = ani_get_dry_run();
  ai_aborted = 0;
  ai_abort_req = 0;
  ai_draw_paused = 0;
  ai_show_log = 1;
  ai_child_pid = -1;

  int pad = agdp() * 4;
  ai_card_x = pad;
  ai_card_w = agw() - (pad * 2);
  ai_card_y = cy + agdp();
  ai_card_h = (ag_fontheight(0) * 3) + (agdp() * 20);
  if (ai_card_h > ch / 2) {
    ai_card_h = max(ch / 2, agdp() * 34);
  }
  ai_prog_w  = ai_card_w - (agdp() * 6);
  ai_prog_or = agdp() * 3;

  ai_log_x = cx;
  ai_log_y = ai_card_y + ai_card_h + (agdp() * 2);
  ai_log_w = cw;
  ai_log_h = max((cy + ch) - ai_log_y - agdp(), agdp() * 14);

  pthread_mutex_lock(&ai_lock);
  ai_progress_pos     = 0.0f;
  ai_progress_fract   = 0.0f;
  ai_progress_fract_n = 0;
  ai_progress_fract_c = 0;
  ai_progress_w       = 0;
  ai_phase_idx        = 0;
  ai_progani_pos      = 0;
  ai_files_extracted  = 0;
  ai_io_bytes         = 0;
  ai_last_io_bytes    = 0;
  ai_ema_rate_bps     = 0.0;
  ai_start_ms         = ai_now_ms();
  ai_last_io_ms       = ai_start_ms;
  snprintf(ai_progress_text, sizeof(ai_progress_text),
           ai_dry_run ? "Starting Dry-Run Simulation..." : "Initializing...");
  snprintf(ai_progress_info, sizeof(ai_progress_info),
           ai_dry_run ? "Zero-write validation active" : "Preparing environment...");
  pthread_mutex_unlock(&ai_lock);

  AWINDOWP hWin = aw(bg);
  ai_win        = hWin;
  ai_cv         = &hWin->c;
  ai_run        = 1;

  ai_buftxt = actext(hWin, ai_log_x, ai_log_y, ai_log_w, ai_log_h, NULL, 0);

  /* Live Install Action Bar: [Hide Log / Show Log]  [Abort] */
  int btnH  = max(ph, ag_fontheight(0) + (agdp() * 6));
  int btnY  = py;
  int gap   = agdp() * 3;
  int halfW = (pw - gap) / 2;
  ACONTROLP btnLog   = acbutton(hWin, px, btnY, halfW, btnH, "Hide Log", 0, 20);
  ACONTROLP btnAbort = acbutton(hWin, px + halfW + gap, btnY, pw - halfW - gap, btnH, "Abort", 0, 21);
  (void) btnLog;
  (void) btnAbort;

  aw_set_on_dialog(1);
  ai_draw_phase_card(ai_cv, 0);
  aw_show_ex(hWin, 2, 0, NULL);

#ifdef __EMSCRIPTEN__
  /* Single-threaded Asyncify 5-Phase Live-Install Dry-Run Animation for Browser Simulator */
  {
    static const char * const sim_phases[5] = {
      "Phase 1/5: Verifying Archive & SHA-256 (Browser Dry-Run)",
      "Phase 2/5: Checking Active Slot & Boot Snapshot Readiness",
      "Phase 3/5: Simulating Payload Extraction (Zero-Write)",
      "Phase 4/5: Validating Configuration & Module Overlays",
      "Phase 5/5: Dry-Run Simulation Completed Cleanly"
    };
    int sp;
    for (sp = 0; sp < 5; sp++) {
      ai_phase_idx = sp;
      ai_progress_pos = (float)(sp + 1) * 0.2f;
      snprintf(ai_progress_text, sizeof(ai_progress_text), "%s", sim_phases[sp]);
      snprintf(ai_progress_info, sizeof(ai_progress_info), "WebAssembly Dry-Run  •  %d%%", (sp + 1) * 20);
      ai_append_log_line(NULL, NULL, sim_phases[sp], sim_phases[sp]);
      ai_draw_phase_card(ai_cv, 0);
      aw_draw(hWin);
      int ticks;
      for (ticks = 0; ticks < 28; ticks++) {
        ag_sdl_wasm_pump();
      }
    }
    ai_return_status = 0;
    aw_post(aw_msg(15, 0, 0, 0));
  }
#else
  pthread_t threadProgress, threadInstaller;
  pthread_create(&threadProgress, NULL, ac_progressthread, NULL);
  pthread_create(&threadInstaller, NULL, aroma_install_package, NULL);
#endif

  byte ondispatch = 1;
  byte finished   = 0;

  while (ondispatch) {
    dword msg = aw_dispatch(hWin);

    switch (aw_gm(msg)) {
      case 20: {
          if (!finished) {
            ai_draw_paused = 1;
            usleep(25000);
            ai_show_log = ai_show_log ? 0 : 1;
            ai_buftxt->h = ai_show_log ? ai_log_h : 0;
            acbutton_settext(btnLog, ai_show_log ? "Hide Log" : "Show Log");
            /* Clear region cleanly before redraw */
            ag_draw_ex(ai_cv, ai_bg, 0, ai_log_y, 0, ai_log_y, agw(), ai_log_h + agdp());
            ai_draw_phase_card(ai_cv, 0);
            ani_audio_play("tap");
            ai_draw_paused = 0;
            aw_draw(hWin);
          }
        }
        break;

      case 21: {
          if (!finished) {
            ai_draw_paused = 1;
            usleep(25000);
            byte confirm_abort = aw_confirm(
              hWin,
              "Abort Installation?",
              ai_dry_run
                ? "Stop the current <b>Dry-Run Simulation</b>?"
                : "<b>Warning:</b> Aborting mid-flash may leave the package partially applied.\n\n"
                  "Stop installation safely now?",
              "@alert",
              "Abort Now",
              "Keep Running"
            );
            if (confirm_abort) {
              ai_abort_req = 1;
              ai_aborted   = 1;
              pid_t cpid = ai_child_pid;
              if (cpid > 0) {
                kill(cpid, SIGTERM);
                usleep(250000);
                kill(cpid, SIGKILL);
              }
            }
            ai_draw_paused = 0;
          }
        }
        break;

      case 15: {
          finished = 1;
          ai_run = 0;
          hWin->isActived = 0;
#ifndef __EMSCRIPTEN__
          pthread_join(threadProgress, NULL);
          pthread_join(threadInstaller, NULL);
#endif

          /* Clean finished view: Phase card (complete) + full log + Save Logs / Next */
          int navPad = agdp() * 4;
          aui_drawnav(bg, 0, py - navPad, agw(), ph + (navPad * 2));
          ag_draw_ex(bg, cvf, 0, imgY, 0, 0, cvf->w, cvf->h);
          ag_draw(&hWin->c, bg, 0, 0);

          /* Hide live buttons & rebuild full log */
          btnLog->h = 0;
          btnAbort->h = 0;
          ai_show_log = 1;
          ai_card_y = chkFY;
          int finLogY = ai_card_y + ai_card_h + (agdp() * 2);
          int finLogH = max((chkFY + chkFH) - finLogY, agdp() * 16);
          ai_draw_phase_card(&hWin->c, 1);
          ai_rebuildtxt(cx, finLogY, cw, finLogH);

          int nHeight = ph + agdp() * 4;
          int nLeft = 0, nWidth = 0;
          aui_calc_nav_geom(nHeight, &nLeft, &nWidth);
          int nY = py - agdp() * 2;
          imgbtn(hWin, nLeft, nY, nWidth, nHeight, NULL, (char *) ani_tr("install.save_logs", "Save Logs"), 4, 8);
          ACONTROLP nxtbtn = imgbtn(hWin, nLeft + nWidth + aui_nav_gap(), nY, nWidth, nHeight, aui_next_icon(), acfg()->text_next, 5, 6);
          aw_show_ex(hWin, 4, 0, nxtbtn);
        }
        break;

      case 6: {
          ondispatch = 0;
        }
        break;

      case 8: {
          ai_dump_logs();
        }
        break;
    }
  }

  aw_set_on_dialog(0);
  aw_destroy(hWin);
  return ai_aborted ? 130 : WEXITSTATUS(ai_return_status);
}
