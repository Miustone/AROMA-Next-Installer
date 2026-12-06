/*
 * AROMA-Next Filemanager (ANF): Filesystem Ops, Touch Keyboard, Text Editor & Module Scanner
 */
#include "anf_internal.h"

void afm_join_path(char * out, size_t out_sz, const char * dir, const char * name) {
  if (dir == NULL || dir[0] == '\0' || strcmp(dir, "/") == 0) {
    snprintf(out, out_sz, "/%s", name);
  }
  else {
    size_t len = strlen(dir);
    if (len > 0 && dir[len - 1] == '/') {
      snprintf(out, out_sz, "%s%s", dir, name);
    }
    else {
      snprintf(out, out_sz, "%s/%s", dir, name);
    }
  }
}

void afm_parent_path(const char * path, char * out, size_t out_sz) {
  if (path == NULL || path[0] == '\0' || strcmp(path, "/") == 0) {
    snprintf(out, out_sz, "/");
    return;
  }
  snprintf(out, out_sz, "%s", path);
  size_t len = strlen(out);
  while (len > 1 && out[len - 1] == '/') {
    out[--len] = '\0';
  }
  char * slash = strrchr(out, '/');
  if (slash == NULL || slash == out) {
    snprintf(out, out_sz, "/");
  }
  else {
    *slash = '\0';
  }
}

void afm_format_size(off_t sz, char * out, size_t out_sz) {
  if (sz < 1024) {
    snprintf(out, out_sz, "%lld B", (long long) sz);
  }
  else if (sz < 1024LL * 1024LL) {
    snprintf(out, out_sz, "%.1f KB", (double) sz / 1024.0);
  }
  else if (sz < 1024LL * 1024LL * 1024LL) {
    snprintf(out, out_sz, "%.2f MB", (double) sz / (1024.0 * 1024.0));
  }
  else {
    snprintf(out, out_sz, "%.2f GB", (double) sz / (1024.0 * 1024.0 * 1024.0));
  }
}

void afm_format_mode(mode_t m, char * out, size_t out_sz) {
  char p[10];
  p[0] = (m & S_IRUSR) ? 'r' : '-';
  p[1] = (m & S_IWUSR) ? 'w' : '-';
  p[2] = (m & S_IXUSR) ? 'x' : '-';
  p[3] = (m & S_IRGRP) ? 'r' : '-';
  p[4] = (m & S_IWGRP) ? 'w' : '-';
  p[5] = (m & S_IXGRP) ? 'x' : '-';
  p[6] = (m & S_IROTH) ? 'r' : '-';
  p[7] = (m & S_IWOTH) ? 'w' : '-';
  p[8] = (m & S_IXOTH) ? 'x' : '-';
  p[9] = '\0';
  snprintf(out, out_sz, "%s (%04o)", p, (unsigned)(m & 07777));
}

byte afm_path_exists(const char * p) {
  struct stat st;
  return (p != NULL && lstat(p, &st) == 0) ? 1 : 0;
}

byte afm_dir_exists(const char * p) {
  struct stat st;
  return (p != NULL && stat(p, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
}

void afm_detect_storage_path(char * out, size_t out_sz) {
  if (afm_dir_exists("/sdcard")) {
    snprintf(out, out_sz, "/sdcard");
  }
  else if (afm_dir_exists("/data/media/0")) {
    snprintf(out, out_sz, "/data/media/0");
  }
  else {
    snprintf(out, out_sz, "/");
  }
}

/* Query /proc/mounts for longest-prefix mountpoint covering `path`.
 * Returns 1 if mounted RW, 0 if RO or unknown. */
byte afm_mount_info(const char * path, char * out_mp, size_t mp_sz,
                           char * out_fs, size_t fs_sz) {
  if (out_mp && mp_sz > 0) snprintf(out_mp, mp_sz, "/");
  if (out_fs && fs_sz > 0) snprintf(out_fs, fs_sz, "unknown");

  FILE * fp = fopen("/proc/mounts", "r");
  if (!fp) {
    return 0;
  }

  char line[1024];
  size_t best_len = 0;
  byte best_rw = 0;
  char best_mp[256] = "/";
  char best_fs[64]  = "unknown";
  size_t path_len = strlen(path);

  while (fgets(line, sizeof(line), fp) != NULL) {
    char dev[256], mp[256], fs[64], opts[512];
    if (sscanf(line, "%255s %255s %63s %511s", dev, mp, fs, opts) != 4) {
      continue;
    }
    size_t mplen = strlen(mp);
    byte match = 0;
    if (mplen == 1 && mp[0] == '/') {
      match = 1;
    }
    else if (path_len >= mplen && strncmp(path, mp, mplen) == 0 &&
             (path[mplen] == '\0' || path[mplen] == '/')) {
      match = 1;
    }
    if (match && mplen >= best_len) {
      best_len = mplen;
      snprintf(best_mp, sizeof(best_mp), "%s", mp);
      snprintf(best_fs, sizeof(best_fs), "%s", fs);
      best_rw = 0;
      char * tok = opts;
      while (tok && *tok) {
        char * comma = strchr(tok, ',');
        size_t tlen = comma ? (size_t)(comma - tok) : strlen(tok);
        if (tlen == 2 && strncmp(tok, "rw", 2) == 0) {
          best_rw = 1;
          break;
        }
        tok = comma ? (comma + 1) : NULL;
      }
    }
  }
  fclose(fp);

  if (out_mp && mp_sz > 0) snprintf(out_mp, mp_sz, "%s", best_mp);
  if (out_fs && fs_sz > 0) snprintf(out_fs, fs_sz, "%s", best_fs);
  return best_rw;
}

byte afm_try_remount_rw(const char * path, char * msg, size_t msg_sz) {
  char mp[256], fs[64];
  byte is_rw = afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs));
  if (is_rw) {
    snprintf(msg, msg_sz, "%s (%s) is already mounted RW.", mp, fs);
    return 1;
  }
  if (strcmp(fs, "erofs") == 0) {
    snprintf(msg, msg_sz,
             "%s uses EROFS (read-only by kernel design).\n\n"
             "Use Systemless Modules (/data/adb/modules) or convert partitions beforehand with RO2RW / SystemRW.",
             mp);
    return 0;
  }

  /* Attempt direct mount syscall first */
  if (mount(NULL, mp, NULL, MS_REMOUNT, NULL) == 0) {
    if (afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs))) {
      snprintf(msg, msg_sz, "Successfully remounted %s (%s) as RW.", mp, fs);
      return 1;
    }
  }

  /* Fallback to mount helper binary */
  static const char * mount_bins[] = {
    "/sbin/mount", "/system/bin/mount", "/bin/mount", "/vendor/bin/mount", NULL
  };
  const char * mbin = NULL;
  int i;
  for (i = 0; mount_bins[i] != NULL; i++) {
    if (access(mount_bins[i], X_OK) == 0) {
      mbin = mount_bins[i];
      break;
    }
  }
  if (mbin != NULL) {
    pid_t pid = fork();
    if (pid == 0) {
      int devnull = open("/dev/null", O_WRONLY);
      if (devnull >= 0) {
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        close(devnull);
      }
      execl(mbin, "mount", "-o", "remount,rw", mp, (char *) NULL);
      _exit(127);
    }
    else if (pid > 0) {
      int st = 0;
      waitpid(pid, &st, 0);
    }
  }

  if (afm_mount_info(path, mp, sizeof(mp), fs, sizeof(fs))) {
    snprintf(msg, msg_sz, "Successfully remounted %s (%s) as RW.", mp, fs);
    return 1;
  }

  snprintf(msg, msg_sz,
           "Could not remount %s (%s) as RW.\n\n"
           "The partition may be protected by shared_blocks ext4, dm-verity, or EROFS.",
           mp, fs);
  return 0;
}

/****************************[ FILE OPERATIONS ]*******************************/

byte afm_copy_file(const char * src, const char * dst) {
  struct stat st;
  if (stat(src, &st) != 0) {
    return 0;
  }
  int in_fd = open(src, O_RDONLY);
  if (in_fd < 0) {
    return 0;
  }
  int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 0777);
  if (out_fd < 0) {
    close(in_fd);
    return 0;
  }

  char * buf = (char *) malloc(65536);
  if (!buf) {
    close(in_fd);
    close(out_fd);
    return 0;
  }

  byte ok = 1;
  ssize_t r;
  while ((r = read(in_fd, buf, 65536)) > 0) {
    ssize_t off = 0;
    while (off < r) {
      ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
      if (w <= 0) {
        ok = 0;
        break;
      }
      off += w;
    }
    if (!ok) break;
  }
  if (r < 0) ok = 0;

  free(buf);
  close(in_fd);
  close(out_fd);
  if (ok) {
    chmod(dst, st.st_mode & 07777);
  }
  return ok;
}

static byte afm_is_subpath(const char * parent, const char * child) {
  size_t plen = strlen(parent);
  if (plen == 0) return 0;
  if (strncmp(parent, child, plen) != 0) return 0;
  return (child[plen] == '\0' || child[plen] == '/') ? 1 : 0;
}

byte afm_copy_recursive(const char * src, const char * dst) {
  if (strcmp(src, dst) == 0 || afm_is_subpath(src, dst)) {
    errno = EINVAL;
    return 0;
  }
  struct stat st;
  if (lstat(src, &st) != 0) {
    return 0;
  }

  if (S_ISLNK(st.st_mode)) {
    char target[AFM_PATH_MAX];
    ssize_t n = readlink(src, target, sizeof(target) - 1);
    if (n < 0) return 0;
    target[n] = '\0';
    unlink(dst);
    return (symlink(target, dst) == 0) ? 1 : 0;
  }
  if (S_ISREG(st.st_mode)) {
    return afm_copy_file(src, dst);
  }
  if (S_ISDIR(st.st_mode)) {
    if (mkdir(dst, st.st_mode & 0777) != 0 && errno != EEXIST) {
      return 0;
    }
    DIR * d = opendir(src);
    if (!d) return 0;
    struct dirent * de;
    byte ok = 1;
    while ((de = readdir(d)) != NULL) {
      if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
        continue;
      }
      char csrc[AFM_PATH_MAX], cdst[AFM_PATH_MAX];
      afm_join_path(csrc, sizeof(csrc), src, de->d_name);
      afm_join_path(cdst, sizeof(cdst), dst, de->d_name);
      if (!afm_copy_recursive(csrc, cdst)) {
        ok = 0;
        break;
      }
    }
    closedir(d);
    chmod(dst, st.st_mode & 07777);
    return ok;
  }
  return 0;
}

byte afm_delete_recursive(const char * path) {
  if (path == NULL || path[0] == '\0' || strcmp(path, "/") == 0) {
    errno = EPERM;
    return 0;
  }
  struct stat st;
  if (lstat(path, &st) != 0) {
    return 0;
  }
  if (!S_ISDIR(st.st_mode)) {
    return (unlink(path) == 0) ? 1 : 0;
  }
  DIR * d = opendir(path);
  if (!d) return 0;
  struct dirent * de;
  byte ok = 1;
  while ((de = readdir(d)) != NULL) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
      continue;
    }
    char child[AFM_PATH_MAX];
    afm_join_path(child, sizeof(child), path, de->d_name);
    if (!afm_delete_recursive(child)) {
      ok = 0;
      break;
    }
  }
  closedir(d);
  if (!ok) return 0;
  return (rmdir(path) == 0) ? 1 : 0;
}

byte afm_move_item(const char * src, const char * dst) {
  if (strcmp(src, dst) == 0 || afm_is_subpath(src, dst)) {
    errno = EINVAL;
    return 0;
  }
  if (rename(src, dst) == 0) {
    return 1;
  }
  if (errno == EXDEV) {
    if (!afm_copy_recursive(src, dst)) {
      return 0;
    }
    return afm_delete_recursive(src);
  }
  return 0;
}

/*************************[ DIALOG / UI HELPERS ]******************************/

static void afm_draw_modal_chrome(CANVAS * bg, int winX, int winY, int winW, int winH,
                                  int titH, const char * title) {
  if (!atheme_draw("img.dialog", bg, winX, winY, winW, winH)) {
    ag_roundgrad(bg, winX - 1, winY - 1, winW + 2, winH + 2,
                 acfg()->border, acfg()->border_g, (acfg()->roundsz * agdp()) + 1);
    ag_roundgrad(bg, winX, winY, winW, winH,
                 acfg()->dialogbg, acfg()->dialogbg_g, acfg()->roundsz * agdp());
  }
  if (!atheme_draw("img.dialog.titlebar", bg, winX, winY, winW, titH)) {
    ag_roundgrad_ex(bg, winX, winY, winW, titH,
                    acfg()->dlgtitlebg, acfg()->dlgtitlebg_g,
                    acfg()->roundsz * agdp(), 1, 1, 0, 0);
  }
  int dlg_id = atheme_id("img.dialog");
  if (!(dlg_id >= 0 && acfg()->theme_9p[dlg_id]) && acfg()->border != acfg()->dialogbg) {
    int bw = agdp() / 3;
    if (bw < 2) bw = 2;
    int bh = (bw > 2) ? 2 : bw;
    ag_rect(bg, winX, winY, winW, bw, acfg()->border);
    ag_rect(bg, winX, winY + winH - bw, winW, bw, acfg()->border);
    ag_rect(bg, winX, winY, bw, winH, acfg()->border);
    ag_rect(bg, winX + winW - bw, winY, bw, winH, acfg()->border);
    if (titH > bw) {
      ag_rect(bg, winX, winY + titH - bh, winW, bh, acfg()->border);
    }
  }
  int titW = ag_txtwidth((char *) title, 1);
  int titX = winX + (winW - titW) / 2;
  int titY = winY + (titH - ag_fontheight(1)) / 2;
  ag_textf(bg, titW, titX + 1, titY + 1, (char *) title, acfg()->dlgtitlebg_g, 1);
  ag_text(bg, titW, titX, titY, (char *) title, acfg()->dlgtitlefg, 1);
}

/* Modal picker menu returning 0-based selected index, or -1 if cancelled. */
int afm_action_sheet(AWINDOWP parent, const char * title,
                            const char ** items, const char ** descs, int count) {
  if (count <= 0) return -1;

  int pad  = agdp() * 4;
  int winW = agw() - (pad * 2);
  int btnH = agdp() * 20;
  int titH = ag_fontheight(1) + (pad * 2);
  int maxListH = (agh() * 58) / 100;
  int estItemH = ag_fontheight(0) * 3 + (agdp() * 6);
  int listH = estItemH * count;
  if (listH > maxListH) listH = maxListH;
  if (listH < (agh() * 25) / 100) listH = (agh() * 25) / 100;

  int winH  = titH + listH + btnH + (pad * 3);
  int winX  = pad;
  int winY  = (agh() - winH) / 2;
  int listX = winX + pad;
  int listW = winW - (pad * 2);
  int listY = winY + titH + pad;
  int btnY  = listY + listH + pad;

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  ag_rectopa(&bg, 0, 0, agw(), agh(), AG_COLOR_BLACK, 175);
  afm_draw_modal_chrome(&bg, winX, winY, winW, winH, titH, title);

  AWINDOWP hWin = aw(&bg);
  ACONTROLP menu = acmenu(hWin, listX, listY, listW, listH, 6);
  int i;
  for (i = 0; i < count; i++) {
    acmenu_add(menu, (char *) items[i], (char *)(descs && descs[i] ? descs[i] : ""), "");
  }
  acbutton(hWin, listX, btnY, listW, btnH, acfg()->text_back, 0, 5);

  aw_set_on_dialog(1);
  aw_show_ex(hWin, 4, 0, NULL);

  int picked = -1;
  byte loop = 1;
  while (loop) {
    dword msg = aw_dispatch(hWin);
    switch (aw_gm(msg)) {
      case 6:
        picked = acmenu_getselectedindex(menu);
        loop = 0;
        break;
      case 5:
        picked = -1;
        loop = 0;
        break;
    }
  }

  aw_destroy(hWin);
  ag_ccanvas(&bg);
  aw_set_on_dialog(0);
  if (parent != NULL) {
    aw_draw(parent);
  }
  return picked;
}

/***********************[ ON-SCREEN TOUCH KEYBOARD ]***************************/

static void afm_utf8_pop_char(char * buf) {
  size_t len = strlen(buf);
  if (len == 0) return;
  size_t pos = len - 1;
  while (pos > 0 && (((unsigned char) buf[pos]) & 0xC0u) == 0x80u) {
    pos--;
  }
  buf[pos] = '\0';
}

/* Modern Gboard-style Material You Touch Keyboard (shared by ANF, Edify inputbox() & ani-wizard.json).
 * Features:
 *   - Bottom-docked Material You keyboard deck + floating Material 3 input card with accent caret
 *   - Dedicated number row, staggered QWERTY rows, 1-shot Shift + Caps Lock, 2 symbol pages, toolbar chips
 *   - Zero per-keystroke window rebuilds (direct partial canvas updates + floating key preview popup)
 *   - Responsive Portrait & Landscape sizing across all 5 procedural themes (AMOLED/Dark/Light/HC/Nord)
 * Returns 1 if user confirmed (out_buf updated), 0 if cancelled / Back. */

typedef struct {
  int x, y, w, h;
  const char * label;
  const char * insert;
  byte kind; /* 0=char, 1=num, 2=shift, 3=del, 4=sym, 5=space, 6=ok, 7=cancel, 8=clear, 9=chip */
  byte active;
} AFM_KBD_KEY;

#define AFM_KBD_MAX_KEYS 64

static void afm_kbd_draw_key(CANVAS * cv, const AFM_KBD_KEY * k, byte pressed, byte is_light_key) {
  int r;
  if (k->kind == 5 || k->kind == 6 || k->kind == 7 || k->kind == 8 || k->kind == 9) {
    r = min(k->h / 2, agdp() * 6);
  }
  else {
    r = min(k->h / 4, agdp() * 3);
  }
  if (r < 2) r = 2;

  color bg, rim, fg;
  if (k->kind == 6) {
    /* Accent Enter / Done pill (signature Gboard action button) */
    bg  = pressed ? ag_calculatealpha(acfg()->selectbg, acfg()->winbg, 60) : acfg()->selectbg;
    rim = bg;
    fg  = acfg()->selectfg;
  }
  else if (pressed) {
    bg  = acfg()->selectbg;
    rim = acfg()->selectbg;
    fg  = acfg()->selectfg;
  }
  else if (k->kind == 2 && k->active == 2) {
    /* Caps Lock active: solid accent */
    bg  = acfg()->selectbg;
    rim = acfg()->selectbg;
    fg  = acfg()->selectfg;
  }
  else if (k->kind == 2 && k->active == 1) {
    /* One-shot Shift active: tinted accent surface + accent border */
    bg  = ag_calculatealpha(acfg()->controlbg, acfg()->selectbg, 55);
    rim = acfg()->selectbg;
    fg  = acfg()->controlfg;
  }
  else if (is_light_key) {
    /* Regular letter / number key */
    bg  = acfg()->controlbg;
    rim = ag_calculatealpha(acfg()->controlbg, acfg()->border, 95);
    fg  = acfg()->controlfg;
  }
  else {
    /* Tonal modifier / toolbar key (Gboard secondary key tone) */
    bg  = ag_calculatealpha(acfg()->dialogbg, acfg()->controlbg, 130);
    rim = ag_calculatealpha(acfg()->dialogbg, acfg()->border, 120);
    fg  = (k->kind == 5) ? acfg()->textfg_gray : acfg()->controlfg;
  }

  ag_roundgrad(cv, k->x, k->y, k->w, k->h, rim, rim, r);
  if (k->w > 2 && k->h > 2) {
    ag_roundgrad(cv, k->x + 1, k->y + 1, k->w - 2, k->h - 2, bg, bg, max(r - 1, 1));
  }

  if (k->label && k->label[0]) {
    byte use_big = (k->kind == 0 && strlen(k->label) == 1 && k->h >= agdp() * 14) ? 1 : 0;
    int tw = ag_txtwidth(k->label, use_big);
    int th = ag_fontheight(use_big);
    if (tw > k->w - (agdp() * 2) && use_big) {
      use_big = 0;
      tw = ag_txtwidth(k->label, 0);
      th = ag_fontheight(0);
    }
    int tx = k->x + ((k->w - tw) / 2);
    int ty = k->y + ((k->h - th) / 2);
    if (tx < k->x + 2) tx = k->x + 2;
    ag_text(cv, min(k->w - 4, tw + agdp()), tx, ty, k->label, fg, use_big);
  }
}

static void afm_kbd_draw_popup(CANVAS * cv, const AFM_KBD_KEY * k) {
  if (!k || (k->kind != 0 && k->kind != 1) || !k->label || !k->label[0]) return;
  int popW = max(k->w + agdp() * 4, agdp() * 15);
  int popH = max(k->h + agdp() * 4, agdp() * 16);
  int popX = k->x + ((k->w - popW) / 2);
  int popY = k->y - popH - (agdp() * 2);
  if (popX < agdp()) popX = agdp();
  if (popX + popW > agw() - agdp()) popX = agw() - agdp() - popW;
  if (popY < agdp()) popY = agdp();

  int r = min(popH / 4, agdp() * 4);
  ag_roundgrad(cv, popX - 1, popY - 1, popW + 2, popH + 2, acfg()->border, acfg()->border, r + 1);
  ag_roundgrad(cv, popX, popY, popW, popH, acfg()->selectbg, acfg()->selectbg, r);
  int tw = ag_txtwidth(k->label, 1);
  int th = ag_fontheight(1);
  ag_text(cv, min(popW - 4, tw + agdp()), popX + (popW - tw) / 2, popY + (popH - th) / 2,
          k->label, acfg()->selectfg, 1);
}

static int afm_kbd_build_layout(AFM_KBD_KEY * keys, int kbX, int kbY, int kbW,
                                int tbH, int numH, int keyH, int kgap, int rgap,
                                byte sym_page, byte shift_state) {
  static const char * nums[10]       = { "1","2","3","4","5","6","7","8","9","0" };
  static const char * q_low[10]      = { "q","w","e","r","t","y","u","i","o","p" };
  static const char * q_up[10]       = { "Q","W","E","R","T","Y","U","I","O","P" };
  static const char * a_low[9]       = { "a","s","d","f","g","h","j","k","l" };
  static const char * a_up[9]        = { "A","S","D","F","G","H","J","K","L" };
  static const char * z_low[7]       = { "z","x","c","v","b","n","m" };
  static const char * z_up[7]        = { "Z","X","C","V","B","N","M" };

  static const char * s1_r1[10]      = { "@","#","$","_","&","-","+","(",")","/" };
  static const char * s1_r2[10]      = { "*","\"","'",":",";","!","?","~","=","%" };
  static const char * s1_r3[7]       = { "\\","|","[","]","{","}","^" };

  static const char * s2_r1[10]      = { "`","~","|","<",">","{","}","[","]","\\" };
  static const char * s2_r2[10]      = { "!","@","#","$","%","^","&","*","(",")" };
  static const char * s2_r3[7]       = { "-","_","+","=",":",";","/" };

  static const char * chips[4]       = { "_", "-", "/", "." };

  int n = 0;
  int padX = agdp() * 2;
  int innerX = kbX + padX;
  int innerW = kbW - (padX * 2);
  int y = kbY + rgap;

  /* Row 0: Gboard-style Utility Toolbar (Cancel | _ - / . | Clear) */
  int sideW = max((innerW * 19) / 100, agdp() * 20);
  int midGap = agdp() * 2;
  int midW = innerW - (sideW * 2) - (midGap * 2);
  int chipW = (midW - (kgap * 3)) / 4;

  keys[n++] = (AFM_KBD_KEY){ innerX, y, sideW, tbH, "Cancel", NULL, 7, 0 };
  int cx = innerX + sideW + midGap;
  int i;
  for (i = 0; i < 4; i++) {
    keys[n++] = (AFM_KBD_KEY){ cx + i * (chipW + kgap), y, chipW, tbH, chips[i], chips[i], 9, 0 };
  }
  keys[n++] = (AFM_KBD_KEY){ innerX + innerW - sideW, y, sideW, tbH, "Clear", NULL, 8, 0 };
  y += tbH + rgap;

  /* Row 1: Dedicated Number Row (1..0) */
  int keyW10 = (innerW - (kgap * 9)) / 10;
  int r10Off = (innerW - (keyW10 * 10 + kgap * 9)) / 2;
  for (i = 0; i < 10; i++) {
    keys[n++] = (AFM_KBD_KEY){ innerX + r10Off + i * (keyW10 + kgap), y, keyW10, numH, nums[i], nums[i], 1, 0 };
  }
  y += numH + rgap;

  /* Row 2: QWERTY top row (10 keys) */
  const char * const * r1 = (sym_page == 0) ? ((shift_state > 0) ? q_up : q_low)
                                            : ((sym_page == 1) ? s1_r1 : s2_r1);
  for (i = 0; i < 10; i++) {
    keys[n++] = (AFM_KBD_KEY){ innerX + r10Off + i * (keyW10 + kgap), y, keyW10, keyH, r1[i], r1[i], 0, 0 };
  }
  y += keyH + rgap;

  /* Row 3: ASDFGHJKL (authentic Gboard 9-key staggered row; 10 keys on symbol pages) */
  if (sym_page == 0) {
    const char * const * r2 = (shift_state > 0) ? a_up : a_low;
    int r9Tot = keyW10 * 9 + kgap * 8;
    int r9Off = (innerW - r9Tot) / 2;
    for (i = 0; i < 9; i++) {
      keys[n++] = (AFM_KBD_KEY){ innerX + r9Off + i * (keyW10 + kgap), y, keyW10, keyH, r2[i], r2[i], 0, 0 };
    }
  }
  else {
    const char * const * r2 = (sym_page == 1) ? s1_r2 : s2_r2;
    for (i = 0; i < 10; i++) {
      keys[n++] = (AFM_KBD_KEY){ innerX + r10Off + i * (keyW10 + kgap), y, keyW10, keyH, r2[i], r2[i], 0, 0 };
    }
  }
  y += keyH + rgap;

  /* Row 4: [Shift / =<] + 7 keys (ZXCVBNM) + [Del] */
  const char * const * r3 = (sym_page == 0) ? ((shift_state > 0) ? z_up : z_low)
                                            : ((sym_page == 1) ? s1_r3 : s2_r3);
  int mid7W = keyW10 * 7 + kgap * 6;
  int modW  = (innerW - mid7W - (kgap * 2)) / 2;
  const char * shiftLbl = (sym_page == 0)
                            ? ((shift_state == 2) ? "CAPS" : ((shift_state == 1) ? "SHIFT" : "Shift"))
                            : ((sym_page == 1) ? "=\\<" : "1/2");
  keys[n++] = (AFM_KBD_KEY){ innerX, y, modW, keyH, shiftLbl, NULL, 2, (sym_page == 0) ? shift_state : 0 };
  int zX = innerX + modW + kgap;
  for (i = 0; i < 7; i++) {
    keys[n++] = (AFM_KBD_KEY){ zX + i * (keyW10 + kgap), y, keyW10, keyH, r3[i], r3[i], 0, 0 };
  }
  int delX = zX + mid7W + kgap;
  int delW = (innerX + innerW) - delX;
  keys[n++] = (AFM_KBD_KEY){ delX, y, delW, keyH, "Del", NULL, 3, 0 };
  y += keyH + rgap;

  /* Row 5: Bottom Gboard Bar ([?123/ABC] [,] [   Space   ] [.] [OK]) */
  int wSym   = (innerW * 16) / 100;
  int wComma = keyW10;
  int wDot   = keyW10;
  int wOk    = (innerW * 18) / 100;
  int wSpc   = innerW - (wSym + wComma + wDot + wOk + kgap * 4);
  int bx     = innerX;

  keys[n++] = (AFM_KBD_KEY){ bx, y, wSym, keyH, (sym_page == 0) ? "?123" : "ABC", NULL, 4, 0 };
  bx += wSym + kgap;
  keys[n++] = (AFM_KBD_KEY){ bx, y, wComma, keyH, ",", ",", 0, 0 };
  bx += wComma + kgap;
  keys[n++] = (AFM_KBD_KEY){ bx, y, wSpc, keyH, "Space", " ", 5, 0 };
  bx += wSpc + kgap;
  keys[n++] = (AFM_KBD_KEY){ bx, y, wDot, keyH, ".", ".", 0, 0 };
  bx += wDot + kgap;
  keys[n++] = (AFM_KBD_KEY){ bx, y, (innerX + innerW) - bx, keyH, acfg()->text_ok, NULL, 6, 0 };

  return n;
}

static int afm_kbd_hit_test(const AFM_KBD_KEY * keys, int n, int tx, int ty, int pad_tol) {
  int i;
  for (i = 0; i < n; i++) {
    if (tx >= keys[i].x && tx < keys[i].x + keys[i].w &&
        ty >= keys[i].y && ty < keys[i].y + keys[i].h) {
      return i;
    }
  }
  /* Slight gap tolerance so fast finger typing between keys still lands cleanly */
  int best = -1;
  int best_d2 = pad_tol * pad_tol + 1;
  for (i = 0; i < n; i++) {
    if (tx >= keys[i].x - pad_tol && tx < keys[i].x + keys[i].w + pad_tol &&
        ty >= keys[i].y - pad_tol && ty < keys[i].y + keys[i].h + pad_tol) {
      int cx = keys[i].x + keys[i].w / 2;
      int cy = keys[i].y + keys[i].h / 2;
      int dx = tx - cx;
      int dy = ty - cy;
      int d2 = dx * dx + dy * dy;
      if (d2 < best_d2) {
        best_d2 = d2;
        best = i;
      }
    }
  }
  return best;
}

byte afm_input_dialog_ex(AWINDOWP parent, const char * title, const char * desc,
                         const char * initial, char * out_buf, size_t out_sz, int max_len) {
  if (max_len <= 0 || max_len > 511) {
    max_len = 511;
  }

  char text[512];
  snprintf(text, sizeof(text), "%s", (initial != NULL) ? initial : "");
  if ((int) strlen(text) > max_len) {
    text[max_len] = '\0';
  }

  byte sym_page    = 0; /* 0 = letters, 1 = symbols 1/2, 2 = symbols 2/2 */
  byte shift_state = 0; /* 0 = lower, 1 = one-shot Shift, 2 = Caps Lock */
  byte result      = 0;

  byte landscape = (agw() > agh()) ? 1 : 0;
  int pad   = agdp() * (landscape ? 3 : 4);
  int kgap  = max(agdp() - 2, 3);
  int rgap  = max(agdp() + 1, 4);
  int tbH   = agdp() * (landscape ? 9 : 11);
  int keyH  = agdp() * (landscape ? 13 : 19);
  int numH  = max((keyH * 78) / 100, ag_fontheight(0) + (agdp() * 3));
  int safeB = agdp() * (landscape ? 2 : 5);

  /* Ensure keyboard deck never exceeds 52% of screen height (Portrait) or 60% (Landscape) */
  int maxDeckH = (agh() * (landscape ? 60 : 52)) / 100;
  int deckH = rgap + tbH + rgap + numH + rgap + (keyH * 4) + (rgap * 3) + safeB;
  if (deckH > maxDeckH) {
    int fixedH = rgap * 6 + safeB;
    int avail  = max(maxDeckH - fixedH, agdp() * 48);
    keyH = max((avail * 100) / 560, ag_fontheight(0) + (agdp() * 2));
    numH = max((keyH * 80) / 100, ag_fontheight(0) + agdp());
    tbH  = max((keyH * 72) / 100, ag_fontheight(0) + agdp());
    deckH = rgap + tbH + rgap + numH + rgap + (keyH * 4) + (rgap * 3) + safeB;
  }

  int kbW = landscape ? min(agw(), agdp() * 280) : agw();
  int kbX = (agw() - kbW) / 2;
  int kbY = agh() - deckH;

  /* Top Floating Material 3 Input Card */
  int cardW = aw_modal_width(pad, landscape ? 280 : 240);
  int cardX = (agw() - cardW) / 2;
  int inW   = cardW - (pad * 2);
  int titH  = ag_fontheight(1) + (pad * 2);
  int descH = 0;
  if (desc != NULL && desc[0] != '\0') {
    descH = ag_txtheight(inW, (char *) desc, 0) + (agdp() * 2);
    int maxDescH = ag_fontheight(0) * (landscape ? 2 : 3) + (agdp() * 2);
    if (descH > maxDescH) descH = maxDescH;
  }
  int boxH  = ag_fontheight(0) + (agdp() * 10);
  int cardH = titH + descH + boxH + (pad * 2);
  int availTop = kbY - (pad * 2);
  if (cardH > availTop && descH > 0) {
    descH = 0;
    cardH = titH + boxH + (pad * 2);
  }
  int cardY = (kbY - cardH) / 2;
  if (cardY < pad) cardY = pad;
  int inX   = cardX + pad;
  int descY = cardY + titH;
  int boxY  = descY + descH;

  /* Mute parent window & capture clean dimmed backdrop once */
  if (parent != NULL) {
    parent->isActived = 0;
  }
  aw_set_on_dialog(1);

  CANVAS saved_bg;
  ag_canvas(&saved_bg, agw(), agh());
  ag_draw(&saved_bg, agc(), 0, 0);

  CANVAS backdrop;
  ag_canvas(&backdrop, agw(), agh());
  ag_draw(&backdrop, &saved_bg, 0, 0);
  ag_rectopa(&backdrop, 0, 0, agw(), agh(), AG_COLOR_BLACK, 185);

  /* Draw static Material 3 Input Card shell onto backdrop */
  int cardR = agdp() * 5;
  ag_roundgrad(&backdrop, cardX - 1, cardY - 1, cardW + 2, cardH + 2, acfg()->border, acfg()->border, cardR + 1);
  ag_roundgrad(&backdrop, cardX, cardY, cardW, cardH, acfg()->dialogbg, acfg()->dialogbg, cardR);
  if (title && title[0]) {
    int tw = ag_txtwidth(title, 1);
    ag_text(&backdrop, min(inW - (agdp() * 14), tw + agdp()), inX, cardY + pad, title, acfg()->dialogfg, 1);
  }
  if (descH > 0 && desc != NULL && desc[0] != '\0') {
    ag_text(&backdrop, inW, inX, descY, (char *) desc, acfg()->textfg_gray, 0);
  }

  /* Draw static Gboard Keyboard Deck background onto backdrop */
  color deck_bg = ag_calculatealpha(acfg()->winbg, acfg()->dialogbg, 170);
  ag_rect(&backdrop, 0, kbY, agw(), 1, acfg()->border);
  ag_rect(&backdrop, 0, kbY + 1, agw(), deckH - 1, deck_bg);

  CANVAS frame;
  ag_canvas(&frame, agw(), agh());

  AFM_KBD_KEY keys[AFM_KBD_MAX_KEYS];
  int key_cnt = 0;
  int pressed_idx = -1;
  byte need_full_redraw = 1;
  byte running = 1;

  while (running) {
    if (need_full_redraw) {
      key_cnt = afm_kbd_build_layout(keys, kbX, kbY, kbW, tbH, numH, keyH, kgap, rgap, sym_page, shift_state);
      ag_draw(&frame, &backdrop, 0, 0);

      /* Draw character counter top-right of input card */
      char cntbuf[24];
      snprintf(cntbuf, sizeof(cntbuf), "%u/%d", (unsigned) strlen(text), max_len);
      int cw = ag_txtwidth(cntbuf, 0);
      ag_text(&frame, cw + agdp(), cardX + cardW - pad - cw,
              cardY + pad + max(0, (ag_fontheight(1) - ag_fontheight(0)) / 2),
              cntbuf, acfg()->textfg_gray, 0);

      /* Draw Material 3 Outlined Input Field with crisp accent focus border + caret */
      int fldR = agdp() * 3;
      ag_roundgrad(&frame, inX, boxY, inW, boxH, acfg()->selectbg, acfg()->selectbg, fldR);
      ag_roundgrad(&frame, inX + 2, boxY + 2, inW - 4, boxH - 4, acfg()->textbg, acfg()->textbg, max(fldR - 1, 1));

      const char * show = text;
      int maxTxtW = inW - (pad * 2) - (agdp() * 2);
      while (*show && ag_txtwidth((char *) show, 0) > maxTxtW) {
        show++;
      }
      int tx = inX + pad;
      int ty = boxY + (boxH - ag_fontheight(0)) / 2;
      int shownW = 0;
      if (*show) {
        shownW = ag_txtwidth((char *) show, 0);
        ag_text(&frame, maxTxtW, tx, ty, (char *) show, acfg()->textfg, 0);
      }
      /* Crisp Material You vertical caret bar */
      int caretH = ag_fontheight(0);
      int caretW = max(agdp() / 3, 2);
      ag_rect(&frame, tx + shownW + 2, ty, caretW, caretH, acfg()->selectbg);

      /* Draw all keyboard keys */
      int i;
      for (i = 0; i < key_cnt; i++) {
        byte is_char = (keys[i].kind == 0 || keys[i].kind == 1) ? 1 : 0;
        afm_kbd_draw_key(&frame, &keys[i], (i == pressed_idx) ? 1 : 0, is_char);
      }
      if (pressed_idx >= 0 && pressed_idx < key_cnt) {
        afm_kbd_draw_popup(&frame, &keys[pressed_idx]);
      }

      ag_draw(NULL, &frame, 0, 0);
      ag_sync();
      need_full_redraw = 0;
    }

    ATEV atev;
    int action = atouch_wait(&atev);
    switch (action) {
      case ATEV_BACK:
        if (!atev.d) {
          result = 0;
          running = 0;
        }
        break;

      case ATEV_SELECT:
        if (!atev.d) {
          snprintf(out_buf, out_sz, "%s", text);
          ani_audio_play("ok");
          result = 1;
          running = 0;
        }
        break;

      case ATEV_MOUSEDN: {
        int hit = afm_kbd_hit_test(keys, key_cnt, atev.x, atev.y, max(kgap, agdp()));
        if (hit >= 0) {
          pressed_idx = hit;
          vibrate(14);
          need_full_redraw = 1;
        }
        else if (atev.y < cardY) {
          /* Tapping dark scrim above card cancels cleanly */
          result = 0;
          running = 0;
        }
      } break;

      case ATEV_MOUSEMV: {
        if (pressed_idx >= 0) {
          int hit = afm_kbd_hit_test(keys, key_cnt, atev.x, atev.y, max(kgap, agdp()));
          if (hit != pressed_idx) {
            pressed_idx = hit;
            need_full_redraw = 1;
          }
        }
      } break;

      case ATEV_MOUSEUP: {
        int hit = pressed_idx;
        pressed_idx = -1;
        if (hit >= 0 && hit < key_cnt) {
          const AFM_KBD_KEY * k = &keys[hit];
          if (k->kind == 0 || k->kind == 1 || k->kind == 5 || k->kind == 9) {
            if (k->insert != NULL) {
              size_t curlen = strlen(text);
              size_t addlen = strlen(k->insert);
              if (curlen + addlen <= (size_t) max_len && curlen + addlen + 1 < sizeof(text)) {
                strcat(text, k->insert);
                ani_audio_play("tap");
                /* One-shot Shift automatically returns to lowercase after typing a letter */
                if (k->kind == 0 && sym_page == 0 && shift_state == 1) {
                  shift_state = 0;
                }
              }
            }
          }
          else if (k->kind == 2) {
            if (sym_page == 0) {
              shift_state = (byte)((shift_state + 1) % 3); /* lower -> 1-shot Shift -> CAPS -> lower */
            }
            else {
              sym_page = (sym_page == 1) ? 2 : 1;
            }
            ani_audio_play("tap");
          }
          else if (k->kind == 3) {
            afm_utf8_pop_char(text);
            ani_audio_play("back");
          }
          else if (k->kind == 4) {
            sym_page = (sym_page == 0) ? 1 : 0;
            ani_audio_play("tap");
          }
          else if (k->kind == 6) {
            snprintf(out_buf, out_sz, "%s", text);
            ani_audio_play("ok");
            result = 1;
            running = 0;
          }
          else if (k->kind == 7) {
            ani_audio_play("back");
            result = 0;
            running = 0;
          }
          else if (k->kind == 8) {
            text[0] = '\0';
            ani_audio_play("back");
          }
        }
        need_full_redraw = 1;
      } break;
    }
  }

  ag_ccanvas(&frame);
  ag_ccanvas(&backdrop);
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
  return result;
}

byte afm_input_dialog(AWINDOWP parent, const char * title,
                             const char * initial, char * out_buf, size_t out_sz) {
  return afm_input_dialog_ex(parent, title, NULL, initial, out_buf, out_sz, 511);
}

/************************[ TEXT VIEWER & LINE EDITOR ]*************************/

static byte afm_save_lines(const char * path, char ** lines, int line_cnt, mode_t orig_mode) {
  FILE * fp = fopen(path, "wb");
  if (!fp) {
    return 0;
  }
  int i;
  for (i = 0; i < line_cnt; i++) {
    fputs(lines[i], fp);
    fputc('\n', fp);
  }
  int ok = (ferror(fp) == 0) ? 1 : 0;
  if (fclose(fp) != 0) ok = 0;
  if (ok && orig_mode != 0) {
    chmod(path, orig_mode & 07777);
  }
  return (byte) ok;
}

void afm_text_editor(AWINDOWP parent, const char * filepath) {
  struct stat st;
  mode_t orig_mode = 0644;
  byte exists = (stat(filepath, &st) == 0) ? 1 : 0;
  if (exists) {
    orig_mode = st.st_mode;
    if (st.st_size > AFM_MAX_EDIT_SZ) {
      aw_alert(parent, "File Too Large",
               "Text editor supports files up to 256 KB.\nThis file exceeds the limit.",
               "@alert", NULL);
      return;
    }
  }

  char ** lines = (char **) calloc(AFM_MAX_LINES, sizeof(char *));
  if (!lines) return;
  int line_cnt = 0;

  if (exists) {
    FILE * fp = fopen(filepath, "rb");
    if (!fp) {
      free(lines);
      char err[256];
      snprintf(err, sizeof(err), "Cannot open file:\n%s\n(%s)", filepath, strerror(errno));
      aw_alert(parent, "Read Error", err, "@alert", NULL);
      return;
    }
    size_t fsz = (size_t) st.st_size;
    char * raw = (char *) malloc(fsz + 1);
    if (!raw) {
      fclose(fp);
      free(lines);
      return;
    }
    size_t nread = fread(raw, 1, fsz, fp);
    fclose(fp);
    raw[nread] = '\0';

    /* Reject binary files (NUL byte in first 512 bytes) */
    size_t chk = (nread < 512) ? nread : 512;
    size_t k;
    for (k = 0; k < chk; k++) {
      if (raw[k] == '\0') {
        free(raw);
        free(lines);
        aw_alert(parent, "Binary File",
                 "This appears to be a binary file and cannot be edited as plain text.",
                 "@alert", NULL);
        return;
      }
    }

    char * p = raw;
    while (*p && line_cnt < AFM_MAX_LINES) {
      char * nl = strchr(p, '\n');
      size_t llen = nl ? (size_t)(nl - p) : strlen(p);
      while (llen > 0 && p[llen - 1] == '\r') {
        llen--;
      }
      lines[line_cnt] = (char *) malloc(llen + 1);
      if (lines[line_cnt]) {
        memcpy(lines[line_cnt], p, llen);
        lines[line_cnt][llen] = '\0';
        line_cnt++;
      }
      if (!nl) break;
      p = nl + 1;
    }
    free(raw);
  }

  if (line_cnt == 0) {
    lines[0] = strdup("");
    line_cnt = 1;
  }

  byte dirty = 0;
  byte running = 1;
  const char * base = strrchr(filepath, '/');
  base = base ? (base + 1) : filepath;

  while (running) {
    int pad  = agdp() * 2;
    int capH = ag_fontheight(1) + (pad * 2);
    int navH = agdp() * 24;
    int subH = ag_fontheight(0) + (pad * 2);
    int listY = capH + subH;
    int listH = agh() - listY - navH;

    CANVAS bg;
    ag_canvas(&bg, agw(), agh());
    ag_rect(&bg, 0, 0, agw(), agh(), acfg()->winbg);
    if (!atheme_id_draw(0, &bg, 0, 0, agw(), agh())) {
      ag_roundgrad(&bg, 0, 0, agw(), agh(), acfg()->winbg, acfg()->winbg_g, 0);
    }
    if (!atheme_id_draw(1, &bg, 0, 0, agw(), capH)) {
      ag_roundgrad_ex(&bg, 0, 0, agw(), capH, acfg()->titlebg, acfg()->titlebg_g, 0, 1, 1, 0, 0);
    }
    if (!atheme_id_draw(2, &bg, 0, agh() - navH, agw(), navH)) {
      ag_roundgrad_ex(&bg, 0, agh() - navH, agw(), navH, acfg()->navbg, acfg()->navbg_g, 0, 0, 0, 1, 1);
    }

    char hdr[160];
    snprintf(hdr, sizeof(hdr), "%s%s", base, dirty ? " *" : "");
    int hdrW = ag_txtwidth(hdr, 1);
    ag_text(&bg, hdrW, (agw() - hdrW) / 2, pad, hdr, acfg()->titlefg, 1);

    char sub[256];
    snprintf(sub, sizeof(sub), "%d lines • Tap any line to edit/insert/delete", line_cnt);
    ag_rect(&bg, 0, capH, agw(), subH, acfg()->controlbg);
    ag_text(&bg, agw() - pad * 2, pad, capH + pad, sub, acfg()->controlfg, 0);

    AWINDOWP hWin = aw(&bg);
    ACONTROLP menu = acmenu(hWin, 0, listY, agw(), listH, 10);
    int i;
    for (i = 0; i < line_cnt; i++) {
      char lnum[32];
      snprintf(lnum, sizeof(lnum), "Line %03d", i + 1);
      acmenu_add(menu, lines[i][0] ? lines[i] : "(empty line)", lnum, "");
    }

    int btnY = agh() - navH + pad;
    int btnH = navH - (pad * 2);
    int btnW = (agw() - (pad * 4)) / 3;
    acbutton(hWin, pad, btnY, btnW, btnH, acfg()->text_back, 0, 5);
    acbutton(hWin, pad * 2 + btnW, btnY, btnW, btnH, "+ Add Line", 0, 11);
    acbutton(hWin, pad * 3 + btnW * 2, btnY, btnW, btnH, dirty ? "Save *" : "Save", 0, 12);

    aw_show_ex(hWin, 4, 0, NULL);
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);

    if (m == 10) {
      int sel = acmenu_getselectedindex(menu);
      if (sel >= 0 && sel < line_cnt) {
        const char * acts[] = { "Edit Line", "Insert Line Below", "Delete Line" };
        const char * desc[] = { "Modify this line with keyboard", "Insert a new line below", "Remove this line" };
        char ltitle[48];
        snprintf(ltitle, sizeof(ltitle), "Line %d", sel + 1);
        int pick = afm_action_sheet(hWin, ltitle, acts, desc, 3);
        if (pick == 0) {
          char edited[512];
          if (afm_input_dialog(hWin, ltitle, lines[sel], edited, sizeof(edited))) {
            free(lines[sel]);
            lines[sel] = strdup(edited);
            dirty = 1;
          }
        }
        else if (pick == 1 && line_cnt < AFM_MAX_LINES) {
          char added[512];
          if (afm_input_dialog(hWin, "Insert Line", "", added, sizeof(added))) {
            int j;
            for (j = line_cnt; j > sel + 1; j--) {
              lines[j] = lines[j - 1];
            }
            lines[sel + 1] = strdup(added);
            line_cnt++;
            dirty = 1;
          }
        }
        else if (pick == 2) {
          free(lines[sel]);
          int j;
          for (j = sel; j < line_cnt - 1; j++) {
            lines[j] = lines[j + 1];
          }
          line_cnt--;
          if (line_cnt == 0) {
            lines[0] = strdup("");
            line_cnt = 1;
          }
          dirty = 1;
        }
      }
    }
    else if (m == 11 && line_cnt < AFM_MAX_LINES) {
      char added[512];
      if (afm_input_dialog(hWin, "Add New Line", "", added, sizeof(added))) {
        lines[line_cnt++] = strdup(added);
        dirty = 1;
      }
    }
    else if (m == 12) {
      if (afm_save_lines(filepath, lines, line_cnt, orig_mode)) {
        dirty = 0;
        aw_alert(hWin, "Saved", "File saved successfully.", "@info", NULL);
      }
      else {
        char err[256];
        snprintf(err, sizeof(err),
                 "Failed to save file:\n%s\n\nError: %s\n(Check if partition is RW)",
                 filepath, strerror(errno));
        aw_alert(hWin, "Save Failed", err, "@alert", NULL);
      }
    }
    else if (m == 5 || m == 4) {
      if (dirty) {
        if (aw_confirm(hWin, "Unsaved Changes",
                       "Save changes before closing?", "@alert", "Save", "Discard")) {
          afm_save_lines(filepath, lines, line_cnt, orig_mode);
        }
      }
      running = 0;
    }

    aw_destroy(hWin);
    ag_ccanvas(&bg);
  }

  int i;
  for (i = 0; i < line_cnt; i++) {
    free(lines[i]);
  }
  free(lines);
  if (parent != NULL) {
    aw_draw(parent);
  }
}

/**************************[ MODULE MANAGER CORE ]*****************************/

static void afm_parse_module_prop(AFM_MODULE * mod) {
  char ppath[AFM_PATH_MAX];
  afm_join_path(ppath, sizeof(ppath), mod->path, "module.prop");
  snprintf(mod->name, sizeof(mod->name), "%s", mod->id);
  mod->version[0] = '\0';
  mod->author[0]  = '\0';
  mod->desc[0]    = '\0';

  FILE * fp = fopen(ppath, "r");
  if (!fp) return;
  char line[512];
  while (fgets(line, sizeof(line), fp) != NULL) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
      line[--len] = '\0';
    }
    if (strncmp(line, "name=", 5) == 0 && line[5]) {
      snprintf(mod->name, sizeof(mod->name), "%s", line + 5);
    }
    else if (strncmp(line, "version=", 8) == 0) {
      snprintf(mod->version, sizeof(mod->version), "%s", line + 8);
    }
    else if (strncmp(line, "author=", 7) == 0) {
      snprintf(mod->author, sizeof(mod->author), "%s", line + 7);
    }
    else if (strncmp(line, "description=", 12) == 0) {
      snprintf(mod->desc, sizeof(mod->desc), "%s", line + 12);
    }
  }
  fclose(fp);
}

static int afm_cmp_modules(const void * a, const void * b) {
  const AFM_MODULE * ma = (const AFM_MODULE *) a;
  const AFM_MODULE * mb = (const AFM_MODULE *) b;
  return strcasecmp(ma->name, mb->name);
}

int afm_scan_modules(AFM_MODULE * mods, int max_mods) {
  const char * root = "/data/adb/modules";
  DIR * d = opendir(root);
  if (!d) return 0;

  int cnt = 0;
  struct dirent * de;
  while ((de = readdir(d)) != NULL && cnt < max_mods) {
    if (de->d_name[0] == '.') continue;
    char mpath[AFM_PATH_MAX];
    afm_join_path(mpath, sizeof(mpath), root, de->d_name);
    if (!afm_dir_exists(mpath)) continue;

    AFM_MODULE * m = &mods[cnt];
    memset(m, 0, sizeof(*m));
    snprintf(m->id, sizeof(m->id), "%s", de->d_name);
    snprintf(m->path, sizeof(m->path), "%s", mpath);
    afm_parse_module_prop(m);

    char flagp[AFM_PATH_MAX];
    afm_join_path(flagp, sizeof(flagp), mpath, "disable");
    m->disabled = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "remove");
    m->remove_flag = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "update");
    m->update_flag = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "webroot/index.html");
    m->has_webui = afm_path_exists(flagp);
    afm_join_path(flagp, sizeof(flagp), mpath, "action.sh");
    m->has_action = afm_path_exists(flagp);
    cnt++;
  }
  closedir(d);

  if (cnt > 1) {
    qsort(mods, (size_t) cnt, sizeof(AFM_MODULE), afm_cmp_modules);
  }
  return cnt;
}

void afm_touch_file(const char * p) {
  int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd >= 0) close(fd);
}

/**************************[ FILE BROWSER CORE ]*******************************/

static int afm_cmp_entries(const void * a, const void * b) {
  const AFM_ENTRY * ea = (const AFM_ENTRY *) a;
  const AFM_ENTRY * eb = (const AFM_ENTRY *) b;
  if (ea->is_parent != eb->is_parent) return ea->is_parent ? -1 : 1;
  if (ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
  return strcasecmp(ea->name, eb->name);
}

int afm_scan_dir(const char * dirpath, AFM_ENTRY * entries, int max_entries) {
  int cnt = 0;
  if (strcmp(dirpath, "/") != 0 && cnt < max_entries) {
    AFM_ENTRY * pe = &entries[cnt++];
    memset(pe, 0, sizeof(*pe));
    snprintf(pe->name, sizeof(pe->name), "..");
    afm_parent_path(dirpath, pe->fullpath, sizeof(pe->fullpath));
    pe->is_dir    = 1;
    pe->is_parent = 1;
  }

  DIR * d = opendir(dirpath);
  if (!d) return cnt;

  struct dirent * de;
  while ((de = readdir(d)) != NULL && cnt < max_entries) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
      continue;
    }
    if (!afm_show_hidden && de->d_name[0] == '.') {
      continue;
    }
    AFM_ENTRY * e = &entries[cnt];
    memset(e, 0, sizeof(*e));
    snprintf(e->name, sizeof(e->name), "%s", de->d_name);
    afm_join_path(e->fullpath, sizeof(e->fullpath), dirpath, de->d_name);

    struct stat lst, st;
    if (lstat(e->fullpath, &lst) == 0) {
      e->mode    = lst.st_mode;
      e->size    = lst.st_size;
      e->is_link = S_ISLNK(lst.st_mode) ? 1 : 0;
      if (e->is_link && stat(e->fullpath, &st) == 0) {
        e->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
      }
      else {
        e->is_dir = S_ISDIR(lst.st_mode) ? 1 : 0;
      }
    }
    cnt++;
  }
  closedir(d);

  if (cnt > 1) {
    qsort(entries, (size_t) cnt, sizeof(AFM_ENTRY), afm_cmp_entries);
  }
  return cnt;
}

void afm_chmod_dialog(AWINDOWP parent, const AFM_ENTRY * e) {
  const char * items[] = {
    "0644 (rw-r--r--) — Standard File",
    "0755 (rwxr-xr-x) — Executable / Folder",
    "0777 (rwxrwxrwx) — Full Access",
    "0600 (rw-------) — Private File",
    "Custom Octal Mode..."
  };
  const char * descs[] = {
    "Owner read/write, others read",
    "Owner full, others read/execute",
    "Read/write/execute for all",
    "Owner read/write only",
    "Enter custom octal (e.g. 0664)"
  };
  int pick = afm_action_sheet(parent, "Set Permissions (chmod)", items, descs, 5);
  mode_t mode = 0;
  if (pick == 0) mode = 0644;
  else if (pick == 1) mode = 0755;
  else if (pick == 2) mode = 0777;
  else if (pick == 3) mode = 0600;
  else if (pick == 4) {
    char oct[32];
    char cur[16];
    snprintf(cur, sizeof(cur), "%04o", (unsigned)(e->mode & 07777));
    if (!afm_input_dialog(parent, "Octal Mode (e.g. 0644)", cur, oct, sizeof(oct))) {
      return;
    }
    char * endp = NULL;
    unsigned long v = strtoul(oct, &endp, 8);
    if (endp == oct || *endp != '\0' || v > 07777) {
      aw_alert(parent, "Invalid Mode", "Please enter a valid octal permission (0000 - 0777).", "@alert", NULL);
      return;
    }
    mode = (mode_t) v;
  }
  else {
    return;
  }

  if (chmod(e->fullpath, mode) == 0) {
    char okmsg[192];
    snprintf(okmsg, sizeof(okmsg), "Permissions for %s updated to %04o.", e->name, (unsigned) mode);
    aw_alert(parent, "Permissions Updated", okmsg, "@info", NULL);
  }
  else {
    char err[256];
    snprintf(err, sizeof(err), "chmod failed for %s:\n%s", e->name, strerror(errno));
    aw_alert(parent, "chmod Failed", err, "@alert", NULL);
  }
}

void afm_show_properties(AWINDOWP parent, const AFM_ENTRY * e) {
  struct stat lst;
  if (lstat(e->fullpath, &lst) != 0) {
    aw_alert(parent, "Properties", "Cannot stat item.", "@alert", NULL);
    return;
  }
  char szbuf[64], modebuf[64], mp[256], fs[64];
  afm_format_size(lst.st_size, szbuf, sizeof(szbuf));
  afm_format_mode(lst.st_mode, modebuf, sizeof(modebuf));
  byte rw = afm_mount_info(e->fullpath, mp, sizeof(mp), fs, sizeof(fs));

  char linkinfo[320] = "";
  if (S_ISLNK(lst.st_mode)) {
    char tgt[256];
    ssize_t n = readlink(e->fullpath, tgt, sizeof(tgt) - 1);
    if (n >= 0) {
      tgt[n] = '\0';
      snprintf(linkinfo, sizeof(linkinfo), "\n<b>Target:</b> %s", tgt);
    }
  }

  char info[1024];
  snprintf(info, sizeof(info),
           "<b>Path:</b> %s\n"
           "<b>Type:</b> %s%s\n"
           "<b>Size:</b> %s (%lld bytes)\n"
           "<b>Mode:</b> %s\n"
           "<b>Owner:</b> UID %u : GID %u\n"
           "<b>Mount:</b> %s (%s, %s)",
           e->fullpath,
           e->is_link ? "Symlink" : (e->is_dir ? "Directory" : "File"),
           linkinfo,
           szbuf, (long long) lst.st_size,
           modebuf,
           (unsigned) lst.st_uid, (unsigned) lst.st_gid,
           mp, fs, rw ? "RW" : "RO");
  aw_alert(parent, "Item Properties", info, "@info", NULL);
}

