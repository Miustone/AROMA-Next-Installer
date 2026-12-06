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
 * Built-In Preflight & Safety Guard, Pure-C SHA-256 Engine, Boot Mini-Snapshot
 * Backup (with SHA-256 manifest), Root Manager Detection, Module File Conflict
 * Scanner, and Dry-Run Simulation State.
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

#ifndef ANI_HOST_TEST
#include "../../libs/minzip/Zip.h"
#endif
#include "../aroma.h"

static byte ani_dry_run_mode = 0;

byte ani_get_dry_run(void) {
  return ani_dry_run_mode;
}

void ani_set_dry_run(byte on) {
  ani_dry_run_mode = on ? 1 : 0;
}

/**************************[ PURE-C RFC 6234 SHA-256 ]*************************/

typedef struct {
  uint32_t state[8];
  uint64_t bitlen;
  uint8_t  data[64];
  size_t   datalen;
} ANI_SHA256_CTX;

static const uint32_t ANI_SHA256_K[64] = {
  0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
  0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
  0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
  0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
  0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
  0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
  0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
  0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static inline uint32_t ani_rotr32(uint32_t x, uint32_t n) {
  return (x >> n) | (x << (32u - n));
}

static void ani_sha256_transform(ANI_SHA256_CTX * ctx, const uint8_t blk[64]) {
  uint32_t m[64];
  int i;
  for (i = 0; i < 16; i++) {
    m[i] = ((uint32_t) blk[i * 4] << 24) |
           ((uint32_t) blk[i * 4 + 1] << 16) |
           ((uint32_t) blk[i * 4 + 2] << 8) |
           ((uint32_t) blk[i * 4 + 3]);
  }
  for (i = 16; i < 64; i++) {
    uint32_t s0 = ani_rotr32(m[i - 15], 7) ^ ani_rotr32(m[i - 15], 18) ^ (m[i - 15] >> 3);
    uint32_t s1 = ani_rotr32(m[i - 2], 17) ^ ani_rotr32(m[i - 2], 19) ^ (m[i - 2] >> 10);
    m[i] = m[i - 16] + s0 + m[i - 7] + s1;
  }

  uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
  uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];

  for (i = 0; i < 64; i++) {
    uint32_t S1 = ani_rotr32(e, 6) ^ ani_rotr32(e, 11) ^ ani_rotr32(e, 25);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t t1 = h + S1 + ch + ANI_SHA256_K[i] + m[i];
    uint32_t S0 = ani_rotr32(a, 2) ^ ani_rotr32(a, 13) ^ ani_rotr32(a, 22);
    uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    uint32_t t2 = S0 + maj;

    h = g; g = f; f = e; e = d + t1;
    d = c; c = b; b = a; a = t1 + t2;
  }

  ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
  ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void ani_sha256_init(ANI_SHA256_CTX * ctx) {
  ctx->datalen  = 0;
  ctx->bitlen   = 0;
  ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
  ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
  ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
  ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

static void ani_sha256_update(ANI_SHA256_CTX * ctx, const uint8_t * data, size_t len) {
  size_t i = 0;
  if (ctx->datalen > 0) {
    while (i < len && ctx->datalen < 64) {
      ctx->data[ctx->datalen++] = data[i++];
    }
    if (ctx->datalen == 64) {
      ani_sha256_transform(ctx, ctx->data);
      ctx->bitlen += 512;
      ctx->datalen = 0;
    }
  }
  while (i + 64 <= len) {
    ani_sha256_transform(ctx, data + i);
    ctx->bitlen += 512;
    i += 64;
  }
  while (i < len) {
    ctx->data[ctx->datalen++] = data[i++];
  }
}

static void ani_sha256_final(ANI_SHA256_CTX * ctx, uint8_t hash[32]) {
  size_t i = ctx->datalen;
  ctx->bitlen += (uint64_t) ctx->datalen * 8u;
  ctx->data[i++] = 0x80;
  if (i > 56) {
    while (i < 64) ctx->data[i++] = 0x00;
    ani_sha256_transform(ctx, ctx->data);
    i = 0;
  }
  while (i < 56) ctx->data[i++] = 0x00;
  int b;
  for (b = 0; b < 8; b++) {
    ctx->data[63 - b] = (uint8_t)((ctx->bitlen >> (b * 8)) & 0xFFu);
  }
  ani_sha256_transform(ctx, ctx->data);
  for (b = 0; b < 8; b++) {
    hash[b * 4]     = (uint8_t)((ctx->state[b] >> 24) & 0xFFu);
    hash[b * 4 + 1] = (uint8_t)((ctx->state[b] >> 16) & 0xFFu);
    hash[b * 4 + 2] = (uint8_t)((ctx->state[b] >> 8) & 0xFFu);
    hash[b * 4 + 3] = (uint8_t)(ctx->state[b] & 0xFFu);
  }
}

byte ani_sha256_file(const char * path, char hex_out[65]) {
  if (!path || !path[0] || !hex_out) return 0;
  hex_out[0] = '\0';
  int fd = open(path, O_RDONLY);
  if (fd < 0) return 0;

  uint8_t * buf = (uint8_t *) malloc(65536);
  if (!buf) {
    close(fd);
    return 0;
  }

  ANI_SHA256_CTX ctx;
  ani_sha256_init(&ctx);
  ssize_t n;
  byte ok = 1;
  while ((n = read(fd, buf, 65536)) != 0) {
    if (n < 0) {
      if (errno == EINTR) continue;
      ok = 0;
      break;
    }
    ani_sha256_update(&ctx, buf, (size_t) n);
  }
  free(buf);
  close(fd);
  if (!ok) return 0;

  uint8_t digest[32];
  ani_sha256_final(&ctx, digest);
  static const char hex[] = "0123456789abcdef";
  int i;
  for (i = 0; i < 32; i++) {
    hex_out[i * 2]     = hex[(digest[i] >> 4) & 0xF];
    hex_out[i * 2 + 1] = hex[digest[i] & 0xF];
  }
  hex_out[64] = '\0';
  return 1;
}

byte ani_sha256_verify_file(const char * path, const char * expected_hex, char actual_out[65]) {
  char actual[65];
  if (!ani_sha256_file(path, actual)) {
    if (actual_out) actual_out[0] = '\0';
    return 0;
  }
  if (actual_out) {
    memcpy(actual_out, actual, 65);
  }
  if (!expected_hex || !expected_hex[0]) return 0;

  /* Trim leading whitespace & compare first 64 hex chars case-insensitively */
  while (*expected_hex && isspace((unsigned char) *expected_hex)) expected_hex++;
  int i;
  for (i = 0; i < 64; i++) {
    if (!expected_hex[i]) return 0;
    if (tolower((unsigned char) expected_hex[i]) != actual[i]) return 0;
  }
  return 1;
}

/* Check for optional <path>.sha256 or <path>.sha256sum sidecar.
 * Returns: 1 = sidecar found & VERIFIED, -1 = sidecar found & MISMATCH, 0 = no sidecar. */
int ani_sha256_sidecar_check(const char * path, char actual_out[65], char expected_out[65]) {
  if (expected_out) expected_out[0] = '\0';
  if (!ani_sha256_file(path, actual_out)) {
    return 0;
  }
  char sidecar[1088];
  const char * exts[2] = { ".sha256", ".sha256sum" };
  int ei;
  for (ei = 0; ei < 2; ei++) {
    snprintf(sidecar, sizeof(sidecar), "%s%s", path, exts[ei]);
    FILE * f = fopen(sidecar, "r");
    if (!f) continue;
    char line[256] = "";
    if (fgets(line, sizeof(line), f) != NULL) {
      fclose(f);
      char * p = line;
      while (*p && isspace((unsigned char) *p)) p++;
      if (strlen(p) >= 64) {
        if (expected_out) {
          memcpy(expected_out, p, 64);
          expected_out[64] = '\0';
        }
        int i;
        for (i = 0; i < 64; i++) {
          if (tolower((unsigned char) p[i]) != actual_out[i]) {
            return -1;
          }
        }
        return 1;
      }
    }
    else {
      fclose(f);
    }
  }
  return 0;
}

#ifndef ANI_HOST_TEST

/*******************[ SYSTEM HEALTH: BATTERY / SPACE / ROOT ]******************/

static byte ani_read_line_trim(const char * path, char * out, size_t out_sz) {
  FILE * f = fopen(path, "r");
  if (!f) return 0;
  out[0] = '\0';
  if (!fgets(out, (int) out_sz, f)) {
    fclose(f);
    return 0;
  }
  fclose(f);
  size_t n = strlen(out);
  while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) {
    out[--n] = '\0';
  }
  return 1;
}

/* Returns battery percent (0..100), or -1 if unavailable. Sets *charging_out (0/1). */
int ani_battery_info(byte * charging_out) {
  if (charging_out) *charging_out = 0;
  static const char * cap_paths[] = {
    "/sys/class/power_supply/battery/capacity",
    "/sys/class/power_supply/BAT0/capacity",
    "/sys/class/power_supply/bms/capacity",
    NULL
  };
  static const char * st_paths[] = {
    "/sys/class/power_supply/battery/status",
    "/sys/class/power_supply/BAT0/status",
    NULL
  };
  char buf[64];
  int pct = -1;
  int i;
  for (i = 0; cap_paths[i]; i++) {
    if (ani_read_line_trim(cap_paths[i], buf, sizeof(buf)) && buf[0]) {
      pct = atoi(buf);
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
      break;
    }
  }
  for (i = 0; st_paths[i]; i++) {
    if (ani_read_line_trim(st_paths[i], buf, sizeof(buf)) && buf[0]) {
      if (charging_out && (strcasecmp(buf, "Charging") == 0 || strcasecmp(buf, "Full") == 0)) {
        *charging_out = 1;
      }
      break;
    }
  }
  return pct;
}

long long ani_free_space_mb(const char * path) {
  struct statvfs sv;
  if (!path || statvfs(path, &sv) != 0) return -1;
  unsigned long long bytes = (unsigned long long) sv.f_bavail * (unsigned long long) sv.f_frsize;
  return (long long)(bytes / (1024ULL * 1024ULL));
}

void ani_detect_root_manager(char * out, size_t out_sz) {
  if (!out || out_sz == 0) return;
  const char * env_ksu = getenv("KSU");
  const char * env_ap  = getenv("APATCH");
  struct stat st;
  byte has_ksu    = ((env_ksu && strcmp(env_ksu, "true") == 0) ||
                     stat("/data/adb/ksu", &st) == 0 || stat("/data/adb/ksud", &st) == 0);
  byte has_apatch = ((env_ap && strcmp(env_ap, "true") == 0) ||
                     stat("/data/adb/ap", &st) == 0 || stat("/data/adb/apd", &st) == 0);
  byte has_magisk = (stat("/data/adb/magisk", &st) == 0 || stat("/sbin/magisk", &st) == 0 ||
                     stat("/system/bin/magisk", &st) == 0);

  if (has_ksu && has_magisk)      snprintf(out, out_sz, "KernelSU + Magisk");
  else if (has_apatch)            snprintf(out, out_sz, "APatch");
  else if (has_ksu)               snprintf(out, out_sz, "KernelSU");
  else if (has_magisk)            snprintf(out, out_sz, "Magisk");
  else if (stat("/data/adb/modules", &st) == 0) snprintf(out, out_sz, "Root Modules (/data/adb)");
  else                            snprintf(out, out_sz, "None / Recovery-Only");
}

/*******************[ BOOT MINI-SNAPSHOT WITH SHA-256 MANIFEST ]***************/

static byte ani_pf_mkdir_p(const char * path) {
  char tmp[1024];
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

static byte ani_pf_find_part(const char * base, const char * slot, char * out, size_t out_sz) {
  const char * roots[4] = {
    "/dev/block/by-name",
    "/dev/block/bootdevice/by-name",
    "/dev/block/platform/soc/by-name",
    NULL
  };
  int i;
  for (i = 0; roots[i]; i++) {
    struct stat st;
    if (slot && slot[0]) {
      snprintf(out, out_sz, "%s/%s%s", roots[i], base, slot);
      if (stat(out, &st) == 0) return 1;
    }
    snprintf(out, out_sz, "%s/%s", roots[i], base);
    if (stat(out, &st) == 0) return 1;
  }
  out[0] = '\0';
  return 0;
}

static byte ani_pf_dump_part_sha(const char * dev, const char * dst, unsigned long long * out_bytes, char sha_hex[65]) {
  int rfd = open(dev, O_RDONLY);
  if (rfd < 0) return 0;
  int wfd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (wfd < 0) {
    close(rfd);
    return 0;
  }
  uint8_t * buf = (uint8_t *) malloc(262144);
  if (!buf) {
    close(rfd);
    close(wfd);
    return 0;
  }
  ANI_SHA256_CTX ctx;
  ani_sha256_init(&ctx);
  unsigned long long total = 0;
  byte ok = 1;
  ssize_t n;
  while ((n = read(rfd, buf, 262144)) > 0) {
    ani_sha256_update(&ctx, buf, (size_t) n);
    ssize_t off = 0;
    while (off < n) {
      ssize_t w = write(wfd, buf + off, (size_t)(n - off));
      if (w <= 0) { ok = 0; break; }
      off += w;
    }
    if (!ok) break;
    total += (unsigned long long) n;
  }
  free(buf);
  close(rfd);
  fsync(wfd);
  close(wfd);
  if (!ok || total == 0) {
    unlink(dst);
    return 0;
  }
  uint8_t digest[32];
  ani_sha256_final(&ctx, digest);
  static const char hex[] = "0123456789abcdef";
  int i;
  for (i = 0; i < 32; i++) {
    sha_hex[i * 2]     = hex[(digest[i] >> 4) & 0xF];
    sha_hex[i * 2 + 1] = hex[digest[i] & 0xF];
  }
  sha_hex[64] = '\0';
  if (out_bytes) *out_bytes = total;
  return 1;
}

/* Creates a pre-flash mini-snapshot of active-slot boot / init_boot / dtbo with manifest.sha256.
 * Returns number of partitions backed up (>= 1 on success, 0 on failure). */
int ani_create_boot_snapshot(const char * tag, char * out_dir, size_t out_dir_sz) {
  const char * root = (access("/sdcard", W_OK) == 0) ? "/sdcard/ANI/Backups"
                    : ((access("/data/media/0", W_OK) == 0) ? "/data/media/0/ANI/Backups"
                                                            : "/tmp/ANI/Backups");
  char slot[16] = "";
  aui_get_slot_suffix(slot, sizeof(slot));

  time_t now = time(NULL);
  struct tm tmv;
  localtime_r(&now, &tmv);
  char ts[32];
  strftime(ts, sizeof(ts), "%Y%m%d_%H%M%S", &tmv);

  char dir[1024];
  snprintf(dir, sizeof(dir), "%s/%s_slot%s_%s",
           root, (tag && tag[0]) ? tag : "preflight",
           slot[0] ? slot : "_single", ts);
  if (!ani_pf_mkdir_p(dir)) return 0;

  char manifest_path[1088];
  snprintf(manifest_path, sizeof(manifest_path), "%s/manifest.sha256", dir);
  FILE * mf = fopen(manifest_path, "wb");
  if (mf) {
    fprintf(mf, "# AROMA-Next-Installer Snapshot Manifest\n");
    fprintf(mf, "# slot=%s\n", slot[0] ? slot : "single");
    fprintf(mf, "# timestamp=%s\n", ts);
  }

  const char * names[3] = { "boot", "init_boot", "dtbo" };
  int dumped = 0;
  int i;
  for (i = 0; i < 3; i++) {
    char dev[256] = "";
    if (!ani_pf_find_part(names[i], slot, dev, sizeof(dev))) continue;
    char fname[64], img[1088], sha[65];
    snprintf(fname, sizeof(fname), "%s%s.img", names[i], slot);
    snprintf(img, sizeof(img), "%s/%s", dir, fname);
    unsigned long long bytes = 0;
    if (ani_pf_dump_part_sha(dev, img, &bytes, sha)) {
      if (mf) fprintf(mf, "%s  %s\n", sha, fname);
      dumped++;
    }
  }
  if (mf) fclose(mf);
  if (dumped == 0) {
    unlink(manifest_path);
    rmdir(dir);
    return 0;
  }
  if (out_dir && out_dir_sz > 0) {
    snprintf(out_dir, out_dir_sz, "%s", dir);
  }
  return dumped;
}

/*******************[ ROOT MODULE FILE CONFLICT SCANNER ]**********************/

#define ANI_CONF_MAX_FILES 2048

typedef struct {
  char rel[192];
  char mod_id[64];
} ANI_MOD_FILE_REC;

static void ani_collect_mod_files_rec(const char * base_dir, const char * rel_prefix,
                                      const char * mod_id, ANI_MOD_FILE_REC * recs,
                                      int * count, int max_recs, int depth) {
  if (depth > 8 || *count >= max_recs) return;
  DIR * d = opendir(base_dir);
  if (!d) return;
  struct dirent * de;
  while ((de = readdir(d)) != NULL && *count < max_recs) {
    if (de->d_name[0] == '.') continue;
    char full[1024];
    snprintf(full, sizeof(full), "%s/%s", base_dir, de->d_name);
    char rel[192];
    snprintf(rel, sizeof(rel), "%s/%s", rel_prefix, de->d_name);
    struct stat st;
    if (lstat(full, &st) != 0) continue;
    if (S_ISDIR(st.st_mode)) {
      ani_collect_mod_files_rec(full, rel, mod_id, recs, count, max_recs, depth + 1);
    }
    else {
      snprintf(recs[*count].rel, sizeof(recs[*count].rel), "%s", rel);
      snprintf(recs[*count].mod_id, sizeof(recs[*count].mod_id), "%s", mod_id);
      (*count)++;
    }
  }
  closedir(d);
}

static int ani_mod_rec_cmp(const void * a, const void * b) {
  const ANI_MOD_FILE_REC * ra = (const ANI_MOD_FILE_REC *) a;
  const ANI_MOD_FILE_REC * rb = (const ANI_MOD_FILE_REC *) b;
  int c = strcmp(ra->rel, rb->rel);
  if (c != 0) return c;
  return strcmp(ra->mod_id, rb->mod_id);
}

static int ani_collect_all_active_module_files(ANI_MOD_FILE_REC * recs, int max_recs) {
  int cnt = 0;
  DIR * d = opendir("/data/adb/modules");
  if (!d) return 0;
  static const char * roots[5] = { "system", "vendor", "product", "system_ext", "odm" };
  struct dirent * de;
  while ((de = readdir(d)) != NULL && cnt < max_recs) {
    if (de->d_name[0] == '.') continue;
    char mdir[512], dis[560], rem[560];
    snprintf(mdir, sizeof(mdir), "/data/adb/modules/%s", de->d_name);
    struct stat st;
    if (stat(mdir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
    snprintf(dis, sizeof(dis), "%s/disable", mdir);
    snprintf(rem, sizeof(rem), "%s/remove", mdir);
    if (stat(dis, &st) == 0 || stat(rem, &st) == 0) continue;
    int ri;
    for (ri = 0; ri < 5 && cnt < max_recs; ri++) {
      char sub[600], pref[64];
      snprintf(sub, sizeof(sub), "%s/%s", mdir, roots[ri]);
      if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) {
        snprintf(pref, sizeof(pref), "/%s", roots[ri]);
        ani_collect_mod_files_rec(sub, pref, de->d_name, recs, &cnt, max_recs, 0);
      }
    }
  }
  closedir(d);
  if (cnt > 1) {
    qsort(recs, (size_t) cnt, sizeof(ANI_MOD_FILE_REC), ani_mod_rec_cmp);
  }
  return cnt;
}

/* Scans all active /data/adb/modules for overlapping overlay files.
 * Returns number of conflicting paths and writes a human-readable report into out_report. */
int ani_scan_module_conflicts_report(char * out_report, size_t out_sz) {
  if (out_report && out_sz > 0) out_report[0] = '\0';
  ANI_MOD_FILE_REC * recs = (ANI_MOD_FILE_REC *) calloc(ANI_CONF_MAX_FILES, sizeof(ANI_MOD_FILE_REC));
  if (!recs) return 0;
  int cnt = ani_collect_all_active_module_files(recs, ANI_CONF_MAX_FILES);
  int conflicts = 0;
  size_t pos = 0;
  int i = 0;
  while (i < cnt) {
    int j = i + 1;
    while (j < cnt && strcmp(recs[i].rel, recs[j].rel) == 0) j++;
    if (j - i > 1) {
      conflicts++;
      if (out_report && pos + 256 < out_sz) {
        pos += (size_t) snprintf(out_report + pos, out_sz - pos, "• <b>%s</b>\n    Modules: ", recs[i].rel);
        int k;
        for (k = i; k < j && pos + 96 < out_sz; k++) {
          pos += (size_t) snprintf(out_report + pos, out_sz - pos, "%s%s", (k > i) ? ", " : "", recs[k].mod_id);
        }
        pos += (size_t) snprintf(out_report + pos, out_sz - pos, "\n");
      }
    }
    i = j;
  }
  free(recs);
  return conflicts;
}

/* Scans a ZIP archive's system/vendor/product/system_ext/odm entries against active /data/adb/modules.
 * Returns number of files in the ZIP that collide with already-installed active modules. */
int ani_scan_zip_module_conflicts(const char * zip_path, char * out_report, size_t out_sz) {
  if (out_report && out_sz > 0) out_report[0] = '\0';
  if (!zip_path || !zip_path[0]) return 0;

  ZipArchive za;
  if (mzOpenZipArchive(zip_path, &za) != 0) return 0;

  ANI_MOD_FILE_REC * recs = (ANI_MOD_FILE_REC *) calloc(ANI_CONF_MAX_FILES, sizeof(ANI_MOD_FILE_REC));
  if (!recs) {
    mzCloseZipArchive(&za);
    return 0;
  }
  int mcnt = ani_collect_all_active_module_files(recs, ANI_CONF_MAX_FILES);
  int conflicts = 0;
  size_t pos = 0;

  if (mcnt > 0) {
    unsigned int zcnt = mzZipEntryCount(&za);
    unsigned int zi;
    for (zi = 0; zi < zcnt; zi++) {
      const ZipEntry * e = mzGetZipEntryAt(&za, zi);
      if (!e || e->fileNameLen == 0) continue;
      if (e->fileName[e->fileNameLen - 1] == '/') continue;
      char rel[224];
      size_t n = (e->fileNameLen < sizeof(rel) - 2) ? e->fileNameLen : (sizeof(rel) - 2);
      rel[0] = '/';
      memcpy(rel + 1, e->fileName, n);
      rel[n + 1] = '\0';

      if (strncmp(rel, "/system/", 8) != 0 &&
          strncmp(rel, "/vendor/", 8) != 0 &&
          strncmp(rel, "/product/", 9) != 0 &&
          strncmp(rel, "/system_ext/", 12) != 0 &&
          strncmp(rel, "/odm/", 5) != 0) {
        continue;
      }

      /* Binary search recs for rel */
      int lo = 0, hi = mcnt - 1, found = -1;
      while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(recs[mid].rel, rel);
        if (cmp == 0) { found = mid; break; }
        if (cmp < 0) lo = mid + 1;
        else hi = mid - 1;
      }
      if (found >= 0) {
        while (found > 0 && strcmp(recs[found - 1].rel, rel) == 0) found--;
        conflicts++;
        if (out_report && pos + 256 < out_sz && conflicts <= 20) {
          pos += (size_t) snprintf(out_report + pos, out_sz - pos,
                                   "• <b>%s</b> (conflict with <i>%s</i>)\n",
                                   rel, recs[found].mod_id);
        }
      }
    }
  }

  free(recs);
  mzCloseZipArchive(&za);
  return conflicts;
}

/*******************[ INTERACTIVE PREFLIGHT & SAFETY GUARD UI ]****************/

/* Displays a Material 3 Preflight & Safety Guard review dialog before flashing.
 * Options:
 *   min_battery_pct : minimum recommended battery % (default 15)
 *   min_free_mb     : minimum free space in MB on /data (default 128)
 *   expected_sha256 : optional expected SHA-256 of the ZIP (or NULL/"" to check sidecar)
 *   allow_snapshot  : 1 = offer 1-tap boot/init_boot/dtbo snapshot button
 * Returns:
 *   1 = user approved proceed (check ani_get_dry_run() for simulation mode!)
 *   0 = user cancelled / aborted
 */
byte ani_preflight_guard_dialog(AWINDOWP parent, const char * title,
                                int min_battery_pct, long long min_free_mb,
                                const char * expected_sha256, byte allow_snapshot) {
  if (min_battery_pct <= 0) min_battery_pct = 15;
  if (min_free_mb <= 0)     min_free_mb = 128;

  const char * zip_path = getArgv(1);
  ag_setbusy_withtext("Running Preflight & SHA-256 checks...");

  /* 1. SHA-256 integrity */
  char actual_sha[65] = "", expected_sha[65] = "";
  int sha_state = 0; /* 1=verified, 0=computed (no pin), -1=MISMATCH */
  if (expected_sha256 && expected_sha256[0]) {
    sha_state = ani_sha256_verify_file(zip_path, expected_sha256, actual_sha) ? 1 : -1;
    snprintf(expected_sha, sizeof(expected_sha), "%.64s", expected_sha256);
  }
  else {
    sha_state = ani_sha256_sidecar_check(zip_path, actual_sha, expected_sha);
  }

  /* 2. Battery */
  byte charging = 0;
  int batt = ani_battery_info(&charging);
  byte batt_warn = (batt >= 0 && batt < min_battery_pct && !charging) ? 1 : 0;

  /* 3. Free space */
  long long data_mb = ani_free_space_mb("/data");
  long long sd_mb   = ani_free_space_mb((access("/sdcard", R_OK) == 0) ? "/sdcard" : "/data/media/0");
  byte space_warn   = (data_mb >= 0 && data_mb < min_free_mb) ? 1 : 0;

  /* 4. Slot & Root Manager */
  char slot[16] = "";
  aui_get_slot_suffix(slot, sizeof(slot));
  char root_mgr[64] = "";
  ani_detect_root_manager(root_mgr, sizeof(root_mgr));

  /* 5. Module File Conflict Check */
  char conflict_list[1536] = "";
  int conflict_cnt = ani_scan_zip_module_conflicts(zip_path, conflict_list, sizeof(conflict_list));

  char snapshot_dir[512] = "";
  int  snapshot_cnt = 0;

  while (1) {
    char report[3072];
    char sha_short[32] = "(unreadable)";
    if (actual_sha[0]) {
      snprintf(sha_short, sizeof(sha_short), "%.12s...%.8s", actual_sha, actual_sha + 56);
    }

    const char * sha_badge = (sha_state == 1)  ? "<#66BB6A>VERIFIED</#>"
                           : (sha_state == -1) ? "<#EF5350>MISMATCH!</#>"
                                               : "<#90CAF9>COMPUTED</#>";
    char batt_str[96];
    if (batt < 0) {
      snprintf(batt_str, sizeof(batt_str), "Unavailable (AC/Host)");
    }
    else if (batt_warn) {
      snprintf(batt_str, sizeof(batt_str), "<#EF5350><b>%d%% (LOW — min %d%%!)</b></#>", batt, min_battery_pct);
    }
    else {
      snprintf(batt_str, sizeof(batt_str), "<#66BB6A>%d%%%s</#>", batt, charging ? " (Charging)" : "");
    }

    char space_str[128];
    if (data_mb < 0) {
      snprintf(space_str, sizeof(space_str), "/data unavailable");
    }
    else if (space_warn) {
      snprintf(space_str, sizeof(space_str), "<#EF5350><b>/data %lld MB (LOW — min %lld MB)</b></#>", data_mb, min_free_mb);
    }
    else {
      snprintf(space_str, sizeof(space_str), "<#66BB6A>/data %lld MB</#>  •  /sdcard %lld MB",
               data_mb, (sd_mb >= 0) ? sd_mb : 0LL);
    }

    char mod_str[128];
    if (conflict_cnt > 0) {
      snprintf(mod_str, sizeof(mod_str), "<#FFA726><b>%d file conflict(s) detected!</b></#>", conflict_cnt);
    }
    else {
      snprintf(mod_str, sizeof(mod_str), "<#66BB6A>0 file conflicts</#>");
    }

    char snap_str[256];
    if (snapshot_cnt > 0) {
      snprintf(snap_str, sizeof(snap_str), "<#66BB6A>Backed up (%d imgs) -> %s</#>", snapshot_cnt, snapshot_dir);
    }
    else {
      snprintf(snap_str, sizeof(snap_str), "Not created yet (optional 1-tap backup below)");
    }

    snprintf(report, sizeof(report),
             "<b>Package Integrity (SHA-256)</b>\n"
             "  • Status  : %s  (%s)\n\n"
             "<b>Device & Safety Telemetry</b>\n"
             "  • Battery : %s\n"
             "  • Storage : %s\n"
             "  • Slot    : <b>%s</b>  •  Root: <b>%s</b>\n"
             "  • Modules : %s\n"
             "  • Backup  : %s\n"
             "  • Mode    : %s%s%s",
             sha_badge, sha_short,
             batt_str,
             space_str,
             slot[0] ? slot : "single-slot", root_mgr,
             mod_str,
             snap_str,
             ani_get_dry_run() ? "<#FFA726><b>DRY-RUN SIMULATION (0 writes)</b></#>"
                               : "<#66BB6A>Standard Flash</#>",
             (conflict_cnt > 0) ? "\n\n<b>Conflicting Module Files:</b>\n" : "",
             (conflict_cnt > 0) ? conflict_list : "");

    /* Present interactive action choice */
    int pad   = agdp() * 4;
    int winW  = aw_modal_width(pad, 250);
    int inW   = winW - (pad * 2);
    int titH  = ag_fontheight(1) + (pad * 2);
    int btnH  = max(agdp() * 14, ag_fontheight(0) + (agdp() * 6));
    int gap   = agdp() * 2;
    int rows  = allow_snapshot ? 3 : 2;
    int btnAreaH = (btnH * rows) + (gap * (rows - 1)) + (pad * 2);
    int maxBoxH = agh() - titH - btnAreaH - (pad * 4);
    int txtH  = ag_txtheight(inW - (pad * 2), report, 0) + (pad * 2);
    int boxH  = min(max(txtH, agdp() * 44), max(maxBoxH, agdp() * 32));
    int winH  = titH + boxH + btnAreaH;
    if (winH > agh() - (pad * 2)) {
      winH = agh() - (pad * 2);
      boxH = max(winH - titH - btnAreaH, agdp() * 28);
    }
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

    int cardR = agdp() * 5;
    ag_roundgrad(&bg, winX - 1, winY - 1, winW + 2, winH + 2, acfg()->border, acfg()->border, cardR + 1);
    ag_roundgrad(&bg, winX, winY, winW, winH, acfg()->dialogbg, acfg()->dialogbg, cardR);
    ag_text(&bg, inW, winX + pad, winY + pad,
            (title && title[0]) ? (char *) title : (char *) ani_tr("preflight.title", "Preflight & Safety Guard"),
            acfg()->dialogfg, 1);

    AWINDOWP hWin = aw(&bg);
    actext(hWin, winX + pad, winY + titH, inW, boxH, report, 0);

    int by = winY + titH + boxH + pad;
    int halfW = (inW - gap) / 2;
    if (allow_snapshot) {
      acbutton(hWin, winX + pad, by, inW, btnH,
               (snapshot_cnt > 0) ? "Re-Run Boot Snapshot Backup" : "1-Tap Boot Snapshot (boot/init_boot/dtbo)",
               0, 30);
      by += btnH + gap;
    }
    acbutton(hWin, winX + pad, by, inW, btnH,
             ani_get_dry_run() ? "Mode: DRY-RUN SIMULATION (Tap for Normal)" : "Mode: Normal Flash (Tap for Dry-Run)",
             0, 31);
    by += btnH + gap;
    acbutton(hWin, winX + pad, by, halfW, btnH, ani_tr("common.cancel", "Cancel"), 0, 32);
    ACONTROLP goBtn = acbutton(hWin, winX + pad + halfW + gap, by, inW - halfW - gap, btnH,
                               ani_get_dry_run() ? "Run Simulation" : "Continue", 0, 33);

    aw_show_ex(hWin, 5, 0, goBtn);

    int action = 0;
    byte loop = 1;
    while (loop) {
      dword msg = aw_dispatch(hWin);
      switch (aw_gm(msg)) {
        case 30: action = 30; loop = 0; break;
        case 31: action = 31; loop = 0; break;
        case 32: action = 32; loop = 0; break;
        case 33: action = 33; loop = 0; break;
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

    if (action == 30) {
      ag_setbusy_withtext("Backing up boot / init_boot / dtbo...");
      snapshot_cnt = ani_create_boot_snapshot("preflight", snapshot_dir, sizeof(snapshot_dir));
      if (snapshot_cnt > 0) {
        ani_audio_play("ok");
      }
      else {
        ani_audio_play("warn");
        aw_alert(parent, "Snapshot Unavailable",
                 "Could not dump boot partitions (needs root block access to /dev/block/by-name and writable /sdcard).",
                 "@alert", NULL);
      }
      continue;
    }
    if (action == 31) {
      ani_set_dry_run(!ani_get_dry_run());
      ani_audio_play("tap");
      continue;
    }
    if (action == 32) {
      ani_audio_play("back");
      return 0;
    }
    if (action == 33) {
      if (sha_state == -1 && !ani_get_dry_run()) {
        if (!aw_confirm(parent, "SHA-256 Mismatch!",
                        "<b>WARNING:</b> Package SHA-256 does NOT match the expected checksum!\n\n"
                        "Flashing a corrupted archive can brick your device. Continue anyway?",
                        "@alert", "Flash Anyway", "Abort")) {
          continue;
        }
      }
      if (batt_warn && !ani_get_dry_run()) {
        char bq[256];
        snprintf(bq, sizeof(bq),
                 "Battery is at <b>%d%%</b> (below %d%% safety threshold) and not charging.\n\n"
                 "Continue flashing anyway?",
                 batt, min_battery_pct);
        if (!aw_confirm(parent, "Low Battery Warning", bq, "@alert", "Continue", "Cancel")) {
          continue;
        }
      }
      ani_audio_play("ok");
      return 1;
    }
  }
}

#endif /* !ANI_HOST_TEST */
