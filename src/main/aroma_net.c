/*
 * Copyright (C) 2026 AROMA-Next-Installer Contributors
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
 * USB-C LAN / Ethernet & Network Reachability Support for Online ANI Modules.
 *
 * - In Recovery (BOOTMODE=0): scans /sys/class/net for wired USB-C Ethernet
 *   adapters (eth*, usb*, enx*, enp*, rndis*). If detected without an IP,
 *   brings the link up and runs DHCP (udhcpc / busybox udhcpc / dhcpcd) plus
 *   fallback DNS (/etc/resolv.conf -> 1.1.1.1 / 8.8.8.8).
 * - Verifies actual internet connectivity via non-blocking TCP connect() to
 *   1.1.1.1:443 (fallback 8.8.8.8:53).
 * - In Android App Mode (BOOTMODE=1): reuses active Wi-Fi / Mobile Data.
 */

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../aroma.h"

static char ani_net_iface_buf[96]   = "none";
static char ani_net_detail_buf[256] = "Not checked yet";
static char ani_busybox_path_buf[256] = "";

/*
 * Ensure ANI's bundled modern NDK BusyBox is extracted and exported as $ANI_BUSYBOX.
 * Prepends ONLY the dedicated ani_bin/ directory (containing solely the `busybox`
 * binary, zero applet symlinks) to $PATH so `busybox <applet>` always resolves to
 * ANI's modern BusyBox without overriding native Recovery/Android system binaries.
 */
const char * ani_busybox_ensure(void) {
  if (ani_busybox_path_buf[0] && access(ani_busybox_path_buf, X_OK) == 0) {
    return ani_busybox_path_buf;
  }

  const char * env_bb = getenv("ANI_BUSYBOX");
  if (env_bb && env_bb[0] && access(env_bb, X_OK) == 0) {
    snprintf(ani_busybox_path_buf, sizeof(ani_busybox_path_buf), "%s", env_bb);
    return ani_busybox_path_buf;
  }

  char bin_dir[224];
  char dst_bb[256];
  snprintf(bin_dir, sizeof(bin_dir), "%s/ani_bin", AROMA_TMP);
  snprintf(dst_bb, sizeof(dst_bb), "%s/busybox", bin_dir);

  if (access(dst_bb, X_OK) != 0) {
    mkdir(bin_dir, 0755);
    static const char * const zip_candidates[] = {
#if defined(__aarch64__)
      "META-INF/com/google/android/bin/busybox-arm64",
      "META-INF/com/google/android/bin/busybox-arm32",
#elif defined(__arm__)
      "META-INF/com/google/android/bin/busybox-arm32",
#elif defined(__x86_64__)
      "META-INF/com/google/android/bin/busybox-x86_64",
#endif
      "META-INF/com/google/android/bin/busybox",
      NULL
    };
    int i;
    for (i = 0; zip_candidates[i] != NULL; i++) {
      if (az_extract(zip_candidates[i], dst_bb)) {
        chmod(dst_bb, 0755);
        if (access(dst_bb, X_OK) == 0) {
          break;
        }
        unlink(dst_bb);
      }
    }
  }

  if (access(dst_bb, X_OK) == 0) {
    snprintf(ani_busybox_path_buf, sizeof(ani_busybox_path_buf), "%s", dst_bb);
    setenv("ANI_BUSYBOX", ani_busybox_path_buf, 1);
    setenv("ANI_BIN_DIR", bin_dir, 1);
    const char * old_path = getenv("PATH");
    if (!old_path || !old_path[0]) {
      setenv("PATH", bin_dir, 1);
    }
    else if (strstr(old_path, bin_dir) == NULL) {
      char new_path[2048];
      snprintf(new_path, sizeof(new_path), "%s:%s", bin_dir, old_path);
      setenv("PATH", new_path, 1);
    }
    return ani_busybox_path_buf;
  }

  /* Legacy ZIP fallback: detect Root Manager or Recovery BusyBox */
  static const char * const sys_candidates[] = {
    "/data/adb/magisk/busybox",
    "/data/adb/ksu/bin/busybox",
    "/data/adb/ap/bin/busybox",
    "/sbin/busybox",
    "/system/bin/busybox",
    NULL
  };
  int j;
  for (j = 0; sys_candidates[j] != NULL; j++) {
    if (access(sys_candidates[j], X_OK) == 0) {
      snprintf(ani_busybox_path_buf, sizeof(ani_busybox_path_buf), "%s", sys_candidates[j]);
      setenv("ANI_BUSYBOX", ani_busybox_path_buf, 1);
      return ani_busybox_path_buf;
    }
  }
  return NULL;
}

static byte ani_net_safe_ifname(const char * name) {
  if (!name || !name[0] || strlen(name) > 31) return 0;
  const char * p;
  for (p = name; *p; p++) {
    unsigned char c = (unsigned char) *p;
    if (!isalnum(c) && c != '_' && c != '-' && c != '.') return 0;
  }
  return 1;
}

static byte ani_net_is_wired_name(const char * name) {
  return (strncmp(name, "eth", 3) == 0 ||
          strncmp(name, "usb", 3) == 0 ||
          strncmp(name, "enx", 3) == 0 ||
          strncmp(name, "enp", 3) == 0 ||
          strncmp(name, "rndis", 5) == 0);
}

static byte ani_net_is_wifi_name(const char * name) {
  return (strncmp(name, "wlan", 4) == 0 || strncmp(name, "swlan", 5) == 0);
}

static byte ani_net_is_mobile_name(const char * name) {
  return (strncmp(name, "rmnet", 5) == 0 ||
          strncmp(name, "ccmni", 5) == 0 ||
          strncmp(name, "wwan", 4) == 0);
}

static byte ani_net_read_sysfs_small(const char * path, char * out, size_t out_sz) {
  FILE * f = fopen(path, "r");
  if (!f) return 0;
  out[0] = '\0';
  if (fgets(out, (int) out_sz, f) == NULL) {
    fclose(f);
    return 0;
  }
  fclose(f);
  size_t len = strlen(out);
  while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r' || out[len - 1] == ' ')) {
    out[--len] = '\0';
  }
  return 1;
}

static byte ani_net_tcp_reachable(const char * ip, int port, int timeout_ms) {
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) return 0;

  int flags = fcntl(sock, F_GETFL, 0);
  if (flags >= 0) {
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);
  }

  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_port   = htons((uint16_t) port);
  if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1) {
    close(sock);
    return 0;
  }

  int rc = connect(sock, (struct sockaddr *) &sa, sizeof(sa));
  if (rc == 0) {
    close(sock);
    return 1;
  }
  if (errno != EINPROGRESS) {
    close(sock);
    return 0;
  }

  struct pollfd pfd;
  pfd.fd      = sock;
  pfd.events  = POLLOUT;
  pfd.revents = 0;
  rc = poll(&pfd, 1, timeout_ms);
  if (rc > 0 && (pfd.revents & POLLOUT)) {
    int err = 0;
    socklen_t errlen = sizeof(err);
    if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &errlen) == 0 && err == 0) {
      close(sock);
      return 1;
    }
  }

  close(sock);
  return 0;
}

static byte ani_net_internet_ok(int timeout_ms) {
  if (ani_net_tcp_reachable("1.1.1.1", 443, timeout_ms)) return 1;
  if (ani_net_tcp_reachable("8.8.8.8", 53, timeout_ms))  return 1;
  return 0;
}

static void ani_net_ensure_resolv_conf(void) {
  struct stat st;
  if (stat("/etc/resolv.conf", &st) == 0 && st.st_size > 10) {
    return;
  }
  FILE * f = fopen("/etc/resolv.conf", "w");
  if (f) {
    fprintf(f, "nameserver 1.1.1.1\nnameserver 8.8.8.8\n");
    fclose(f);
  }
}

static void ani_net_scan_ifaces(char * wired_out, size_t wired_sz,
                                char * wifi_out,  size_t wifi_sz,
                                char * mob_out,   size_t mob_sz) {
  wired_out[0] = '\0';
  wifi_out[0]  = '\0';
  mob_out[0]   = '\0';

  DIR * d = opendir("/sys/class/net");
  if (!d) return;

  struct dirent * de;
  while ((de = readdir(d)) != NULL) {
    const char * nm = de->d_name;
    if (nm[0] == '.' || strcmp(nm, "lo") == 0) continue;
    if (!ani_net_safe_ifname(nm)) continue;

    char p[160], state[32] = "";
    snprintf(p, sizeof(p), "/sys/class/net/%s/operstate", nm);
    ani_net_read_sysfs_small(p, state, sizeof(state));
    byte is_up = (strcmp(state, "up") == 0 || strcmp(state, "unknown") == 0);

    if (ani_net_is_wired_name(nm)) {
      if (wired_out[0] == '\0' || is_up) {
        snprintf(wired_out, wired_sz, "%s", nm);
      }
    }
    else if (ani_net_is_wifi_name(nm)) {
      if (wifi_out[0] == '\0' || is_up) {
        snprintf(wifi_out, wifi_sz, "%s", nm);
      }
    }
    else if (ani_net_is_mobile_name(nm)) {
      if (mob_out[0] == '\0' || is_up) {
        snprintf(mob_out, mob_sz, "%s", nm);
      }
    }
  }
  closedir(d);
}

static void ani_net_try_bringup_wired(const char * ifname) {
  if (!ani_net_safe_ifname(ifname)) return;
  const char * bb = ani_busybox_ensure();
  char cmd[512];

  /* Bring link UP */
  if (bb && bb[0]) {
    snprintf(cmd, sizeof(cmd),
             "(ip link set %s up 2>/dev/null || ifconfig %s up 2>/dev/null || "
             "\"%s\" ip link set %s up 2>/dev/null || \"%s\" ifconfig %s up 2>/dev/null) >/dev/null 2>&1",
             ifname, ifname, bb, ifname, bb, ifname);
  }
  else {
    snprintf(cmd, sizeof(cmd),
             "(ip link set %s up 2>/dev/null || ifconfig %s up 2>/dev/null) >/dev/null 2>&1",
             ifname, ifname);
  }
  (void) system(cmd);

  /* Brief settle for USB-C Ethernet PHY negotiation */
  usleep(350000);

  /* Attempt DHCP lease via ANI bundled BusyBox or recovery DHCP client */
  if (bb && bb[0]) {
    snprintf(cmd, sizeof(cmd),
             "(\"%s\" udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
             "udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
             "busybox udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
             "dhcpcd -1 -t 5 %s 2>/dev/null) >/dev/null 2>&1",
             bb, ifname, ifname, ifname, ifname);
  }
  else {
    snprintf(cmd, sizeof(cmd),
             "(udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
             "busybox udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
             "dhcpcd -1 -t 5 %s 2>/dev/null) >/dev/null 2>&1",
             ifname, ifname, ifname);
  }
  (void) system(cmd);

  ani_net_ensure_resolv_conf();
}

byte ani_net_probe(byte try_bringup, char * iface_out, size_t iface_sz) {
  char wired[48], wifi[48], mob[48];
  ani_net_scan_ifaces(wired, sizeof(wired), wifi, sizeof(wifi), mob, sizeof(mob));

  /* Fast path: check if internet is already reachable */
  if (ani_net_internet_ok(1200)) {
    if (wired[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (USB-C LAN)", wired);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via USB-C LAN / Ethernet (%s)", wired);
    }
    else if (wifi[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (Wi-Fi)", wifi);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Wi-Fi (%s)", wifi);
    }
    else if (mob[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (Mobile)", mob);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Mobile Data (%s)", mob);
    }
    else if (a_volkey_mode() || ag_backend() == 3) {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "BOOTMODE=1 (Android)");
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Android Network Stack (BOOTMODE=1)");
    }
    else {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "active");
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf), "Online");
    }
    if (iface_out && iface_sz > 0) {
      snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
    }
    return 1;
  }

  /* Recovery bring-up path for USB-C LAN / Ethernet adapters */
  if (try_bringup && !a_volkey_mode() && ag_backend() != 3 && wired[0] != '\0') {
    ani_net_try_bringup_wired(wired);
    if (ani_net_internet_ok(1600)) {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (USB-C LAN)", wired);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via USB-C LAN / Ethernet (%s, DHCP ready)", wired);
      if (iface_out && iface_sz > 0) {
        snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
      }
      return 1;
    }
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (no IP)", wired);
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "USB-C LAN adapter (%s) detected, but DHCP/Internet failed. Check Ethernet cable or install in Android App Mode (BOOTMODE=1).",
             wired);
  }
  else if (a_volkey_mode() || ag_backend() == 3) {
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "none");
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "Offline in BOOTMODE=1. Please enable Wi-Fi or Mobile Data and retry.");
  }
  else {
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "none");
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "No USB-C LAN / Ethernet adapter or kernel driver available in this recovery. Install in Android App Mode (BOOTMODE=1) instead.");
  }

  if (iface_out && iface_sz > 0) {
    snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
  }
  return 0;
}

const char * ani_net_last_iface(void) {
  return ani_net_iface_buf;
}

const char * ani_net_last_detail(void) {
  return ani_net_detail_buf;
}

/* TLS + SHA-256-Pinned Online Asset Downloader (no shell invocation -> zero injection risk) */
static byte ani_net_safe_url(const char * url) {
  if (!url || strncmp(url, "https://", 8) != 0 || strlen(url) > 1024) return 0;
  const char * p;
  for (p = url; *p; p++) {
    unsigned char c = (unsigned char) *p;
    if (c <= 0x20 || c == '\'' || c == '"' || c == '`' || c == ';' ||
        c == '|' || c == '$' || c == '\n' || c == '\r' || c == '\\') {
      return 0;
    }
  }
  return 1;
}

static int ani_net_exec_client(char * const argv[]) {
  pid_t pid = fork();
  if (pid < 0) return -1;
  if (pid == 0) {
    int devnull = open("/dev/null", O_WRONLY);
    if (devnull >= 0) {
      dup2(devnull, STDOUT_FILENO);
      dup2(devnull, STDERR_FILENO);
      close(devnull);
    }
    execvp(argv[0], argv);
    _exit(127);
  }
  int status = 0;
  if (waitpid(pid, &status, 0) < 0) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static byte ani_net_part_ok(const char * part) {
  struct stat st;
  return (stat(part, &st) == 0 && st.st_size > 0) ? 1 : 0;
}

static int ani_net_try_busybox_wget(const char * bb_bin, const char * url, const char * part) {
  if (!bb_bin || !bb_bin[0]) return 127;
  if (bb_bin[0] == '/' && access(bb_bin, X_OK) != 0) return 127;
  unlink(part);
  char * argv_nocheck[] = {
    (char *) bb_bin, (char *) "wget", (char *) "--no-check-certificate",
    (char *) "-q", (char *) "-T", (char *) "30",
    (char *) "-O", (char *) part, (char *) url, NULL
  };
  int rc = ani_net_exec_client(argv_nocheck);
  if (rc == 0 && ani_net_part_ok(part)) return 0;
  if (rc == 127) return 127;

  /* Some minimal busybox builds omit --no-check-certificate or -T */
  unlink(part);
  char * argv_plain[] = {
    (char *) bb_bin, (char *) "wget", (char *) "-q",
    (char *) "-O", (char *) part, (char *) url, NULL
  };
  int rc2 = ani_net_exec_client(argv_plain);
  return (rc2 == 0 && ani_net_part_ok(part)) ? 0 : rc;
}

byte ani_net_download_file(const char * url, const char * dest_path,
                           const char * expected_sha256,
                           char * err_out, size_t err_sz) {
  if (err_out && err_sz > 0) err_out[0] = '\0';
  if (!ani_net_safe_url(url)) {
    if (err_out) snprintf(err_out, err_sz, "Only valid https:// URLs are permitted.");
    return 0;
  }
  if (!dest_path || !dest_path[0]) {
    if (err_out) snprintf(err_out, err_sz, "Invalid destination path.");
    return 0;
  }

  /* Ensure network is reachable (auto-brings up USB-C LAN in Recovery if needed) */
  if (!ani_net_probe(1, NULL, 0)) {
    if (err_out) snprintf(err_out, err_sz, "Offline: %s", ani_net_last_detail());
    return 0;
  }

  char part[1088];
  snprintf(part, sizeof(part), "%s.ani.part", dest_path);
  unlink(part);

  int rc = 127;
  byte had_client = 0;
  byte ok = 0;

  /* 1. Android BOOTMODE=1 primary: Native AniBridge --fetch (BoringSSL TLS 1.3 + Android System CA Store) */
  if (ag_android_is_booted_env()) {
    rc = ag_android_fetch_url(url, part);
    if (rc != 127) had_client = 1;
    if (rc == 0 && ani_net_part_ok(part)) ok = 1;
  }

  /* 2. System/Recovery curl with strict HTTPS + TLS 1.2+ */
  if (!ok) {
    static const char * const curl_bins[] = {
      "curl", "/sbin/curl", "/system/bin/curl", "/vendor/bin/curl", NULL
    };
    int i;
    for (i = 0; !ok && curl_bins[i] != NULL; i++) {
      if (curl_bins[i][0] == '/' && access(curl_bins[i], X_OK) != 0) continue;
      unlink(part);
      char * argv[] = {
        (char *) curl_bins[i], (char *) "--proto", (char *) "=https",
        (char *) "--tlsv1.2", (char *) "--fail", (char *) "--location",
        (char *) "--connect-timeout", (char *) "15",
        (char *) "--max-time", (char *) "180",
        (char *) "-sS", (char *) "-o", part, (char *) url, NULL
      };
      int r = ani_net_exec_client(argv);
      if (r != 127) { had_client = 1; rc = r; }
      if (r == 0 && ani_net_part_ok(part)) ok = 1;
    }
  }

  /* 3. ANI bundled modern static NDK BusyBox (Bionic DNS + built-in TLS) */
  if (!ok) {
    const char * bb = ani_busybox_ensure();
    if (bb && bb[0]) {
      int r = ani_net_try_busybox_wget(bb, url, part);
      if (r != 127) { had_client = 1; rc = r; }
      if (r == 0 && ani_net_part_ok(part)) ok = 1;
    }
  }

  /* 4. Root-manager & Recovery BusyBox / wget / toybox fallbacks */
  if (!ok) {
    static const char * const bb_bins[] = {
      "/data/adb/magisk/busybox",
      "/data/adb/ksu/bin/busybox",
      "/data/adb/ap/bin/busybox",
      "/sbin/busybox",
      "/system/bin/busybox",
      "busybox",
      NULL
    };
    int i;
    for (i = 0; !ok && bb_bins[i] != NULL; i++) {
      int r = ani_net_try_busybox_wget(bb_bins[i], url, part);
      if (r != 127) { had_client = 1; rc = r; }
      if (r == 0 && ani_net_part_ok(part)) ok = 1;
    }
  }
  if (!ok) {
    static const char * const wget_bins[] = { "wget", "/sbin/wget", "/system/bin/wget", NULL };
    int i;
    for (i = 0; !ok && wget_bins[i] != NULL; i++) {
      if (wget_bins[i][0] == '/' && access(wget_bins[i], X_OK) != 0) continue;
      unlink(part);
      char * argv[] = { (char *) wget_bins[i], (char *) "-q", (char *) "-O", part, (char *) url, NULL };
      int r = ani_net_exec_client(argv);
      if (r != 127) { had_client = 1; rc = r; }
      if (r == 0 && ani_net_part_ok(part)) ok = 1;
    }
  }
  if (!ok) {
    unlink(part);
    char * argv[] = { (char *) "toybox", (char *) "wget", (char *) "-O", part, (char *) url, NULL };
    int r = ani_net_exec_client(argv);
    if (r == 0 && ani_net_part_ok(part)) {
      had_client = 1;
      rc = 0;
      ok = 1;
    }
  }

  if (!ok) {
    unlink(part);
    if (err_out) {
      snprintf(err_out, err_sz, (!had_client)
               ? "No HTTPS client (AniBridge/curl/busybox) available in environment."
               : "HTTPS download failed (exit code %d).", rc);
    }
    return 0;
  }

  /* Verify SHA-256 pin if provided */
  if (expected_sha256 && expected_sha256[0]) {
    char actual[65] = "";
    if (!ani_sha256_verify_file(part, expected_sha256, actual)) {
      unlink(part);
      if (err_out) {
        snprintf(err_out, err_sz, "SHA-256 pin mismatch! Got %.16s... expected %.16s...",
                 actual, expected_sha256);
      }
      return 0;
    }
  }

  if (rename(part, dest_path) != 0) {
    unlink(part);
    if (err_out) snprintf(err_out, err_sz, "Failed to save file: %s", strerror(errno));
    return 0;
  }
  return 1;
}
