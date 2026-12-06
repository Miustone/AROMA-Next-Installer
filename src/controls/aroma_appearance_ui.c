/*
 * AROMA-Next UI: Live Appearance Hub, Pickers & Bottom Sheets
 */
#include "aroma_controls_internal.h"

static const char * aw_theme_display_name(const char * id) {
  if (!id || id[0] == '\0' || strcmp(id, "amoled") == 0) return "AMOLED Modern";
  if (strcmp(id, "dark") == 0)         return "Material Dark";
  if (strcmp(id, "light") == 0)        return "Material Light";
  if (strcmp(id, "highcontrast") == 0) return "High-Contrast";
  if (strcmp(id, "nord") == 0)         return "Nord Slate";
  if (strcmp(id, "carbon") == 0)       return "IBM Carbon";
  return id;
}

static const char * aw_accent_display_name(const char * id) {
  if (!id || id[0] == '\0' || strcmp(id, "default") == 0) return "Theme Default";
  if (strcmp(id, "blue") == 0)    return "Pixel Blue";
  if (strcmp(id, "mono") == 0)    return "Monochrome White";
  if (strcmp(id, "emerald") == 0) return "Emerald Green";
  if (strcmp(id, "crimson") == 0) return "Crimson Red";
  if (strcmp(id, "amber") == 0)   return "Warm Amber";
  if (strcmp(id, "violet") == 0)  return "Electric Violet";
  if (strcmp(id, "cyan") == 0)    return "Ice Cyan";
  return id;
}

static const char * aw_font_display_name(const char * id) {
  if (!id || id[0] == '\0')                return "Google Sans";
  if (strcmp(id, "googlesans") == 0)       return "Google Sans";
  if (strcmp(id, "roboto") == 0)           return "Roboto";
  if (strcmp(id, "inter") == 0)            return "Inter";
  if (strcmp(id, "plusjakartasans") == 0)  return "Plus Jakarta Sans";
  if (strcmp(id, "outfit") == 0)           return "Outfit";
  if (strcmp(id, "ubuntu") == 0)           return "Ubuntu";
  if (strcmp(id, "jetbrainsmono") == 0)    return "JetBrains Mono";
  return id;
}

static const char * aw_transition_display_name(const char * id) {
  if (!id || id[0] == '\0')        return "Fade";
  if (strcmp(id, "fade") == 0)     return "Fade";
  if (strcmp(id, "slide") == 0)    return "Slide";
  if (strcmp(id, "stack") == 0)    return "Stack";
  if (strcmp(id, "zoom") == 0)     return "Zoom";
  if (strcmp(id, "none") == 0)     return "None (Instant)";
  return id;
}

void aw_about_dialog(AWINDOWP parent) {
  char unchkmsg[2048];
  char slot[16] = {0};
  aui_get_slot_suffix(slot, sizeof(slot));
  const char * backend_str = (ag_backend() == 3) ? "Android SurfaceControl (GPU)"
                           : ((ag_backend() == 2) ? "DRM/KMS"
                           : ((ag_backend() == 1) ? "fbdev" : "Headless"));

  snprintf(unchkmsg, sizeof(unchkmsg),
           "<b>%s %s</b>\n"
           "%s\n\n"
           "<b>Build:</b> <#selectbg_g>%s</#> (%s)\n"
           "<b>Support:</b> %s\n"
           "<u>%s</u>\n\n"
           "<b>Display:</b> %s  •  %dx%d (dp=%d)%s%s\n"
           "<b>Appearance:</b> %s  •  %s  •  %s\n\n"
           "<b>Package Name:</b>  <#selectbg_g>%s</#>\n"
           "<b>Version:</b>  <#selectbg_g>%s</#>\n"
           "<b>Author:</b>  <#selectbg_g>%s</#>\n"
           "<b>Device:</b>  <#selectbg_g>%s</#>\n"
           "<b>Date / Update:</b>  <#selectbg_g>%s</#>",
           AROMA_NAME,
           AROMA_VERSION,
           AROMA_COPY,
           AROMA_BUILD,
           AROMA_BUILD_CN,
           AROMA_BUILD_A,
           AROMA_BUILD_URL,
           backend_str, agw(), agh(), agdp(),
           slot[0] ? "  •  Slot " : "",
           slot[0] ? ((strcmp(slot, "_a") == 0) ? "A" : ((strcmp(slot, "_b") == 0) ? "B" : slot)) : "",
           aw_theme_display_name(acfg()->themename),
           aw_accent_display_name(aui_get_user_accent()),
           aw_font_display_name(aui_get_user_font()),
           acfg()->rom_name,
           acfg()->rom_version,
           acfg()->rom_author,
           acfg()->rom_device,
           acfg()->rom_date
          );
  aw_alert(parent,
           AROMA_NAME " " AROMA_VERSION,
           unchkmsg,
           "@info",
           NULL);
}

/* Stay-Open Live Preview Picker Dialog:
 * Tapping any item applies it LIVE & redraws the dialog in-place without closing,
 * preserving scroll position so the user can browse & try every option freely!
 * Only tapping "Done" closes the picker. Returns 1 if any change was applied. */
typedef void (*AW_LIVE_APPLY_FN)(int pick_idx, void * ctx);


static byte aw_live_picker_loop(
  AWINDOWP parent,
  const char * title_str,
  const char ** titles,
  const char ** descs,
  int count,
  int active_idx,
  int height_pct,
  AW_LIVE_APPLY_FN apply_fn,
  void * ctx
) {
  if (count <= 0) {
    return 0;
  }

  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();

  int saved_scroll = 0;
  byte any_applied = 0;
  byte first_show = 1;
  byte stay_open = 1;
  int last_winX = 0, last_winY = 0, last_winW = agw(), last_winH = agh();

  while (stay_open) {
    char title[64];
    snprintf(title, sizeof(title), "%s", title_str);
    int titW = ag_txtwidth(title, 1);
    int btnH = agdp() * 20;

    CANVAS alertbg;
    ag_canvas(&alertbg, agw(), agh());
    ag_draw(&alertbg, maskc, 0, 0);

    int listX, listY, listW, listH, btnX, btnY, btnW;

    if (aui_is_m3()) {
      /* Unified Material 3 Tall Modal Bottom Sheet (matches 3-dot & Appearance hub 1:1!) */
      int pad    = agdp() * 5;
      int topPad = agdp() * 10;
      int titH   = ag_fontheight(1) + (agdp() * 5);
      int maxLH  = agh() - aui_statusbar_height() - topPad - titH - btnH - (pad * 3) - (agdp() * 16);
      listH      = (agh() * height_pct) / 100;
      if (listH > maxLH && maxLH > agdp() * 40) listH = maxLH;

      int winW = aw_modal_width(0, 240);
      int winH = topPad + titH + listH + pad + btnH + pad;
      int winX = (agw() - winW) / 2;
      int winY = agh() - winH;
      last_winX = winX; last_winY = winY; last_winW = winW; last_winH = winH;

      aw_draw_bottom_sheet_bg(&alertbg, winX, winY, winW, winH);
      ag_text(&alertbg, titW + (agdp() * 2), winX + ((winW - titW) / 2), winY + topPad, title, acfg_var.dlgtitlefg, 1);

      /* Align acmenu cards pixel-for-pixel with Done button (compensating acmenu's internal agdp()*4 margin) */
      int m3_inset = pad - (agdp() * 4);
      if (m3_inset < 0) m3_inset = 0;
      listX = winX + m3_inset;
      listW = winW - (m3_inset * 2);
      listY = winY + topPad + titH;
      btnX  = winX + pad;
      btnW  = winW - (pad * 2);
      btnY  = listY + listH + pad;
    }
    else {
      int pad  = agdp() * 4;
      int winW = aw_modal_width(pad, 210);
      int winX = (agw() - winW) / 2;
      int titH = ag_fontheight(1) + (pad * 2);

      PNGCANVASP winp = atheme("img.dialog");
      PNGCANVASP titp = atheme("img.dialog.titlebar");
      APNG9 winv, titv;
      int vtitY = -1;
      int vpadB = pad;
      listX = winX + pad;
      listW = winW - (pad * 2);
      int tit_id = atheme_id("img.dialog.titlebar");
      int dlg_id = atheme_id("img.dialog");

      if (titp != NULL && tit_id >= 0 && acfg_var.theme_9p[tit_id] && apng9_calc(titp, &titv, 1)) {
        int tmptitH = titH - (pad * 2);
        titH  = tmptitH + (titv.t + titv.b);
        vtitY = titv.t;
      }
      if (winp != NULL && dlg_id >= 0 && acfg_var.theme_9p[dlg_id] && apng9_calc(winp, &winv, 1)) {
        listW = winW - (winv.l + winv.r);
        listX = winX + winv.l;
        vpadB = winv.b;
      }

      listH = (agh() * height_pct) / 100;
      int winH  = titH + listH + btnH + (pad * 2) + vpadB;
      int winY  = (agh() / 2) - (winH / 2);
      int titX  = winX + ((winW - titW) / 2);
      int titY  = (vtitY != -1) ? (winY + vtitY) : (winY + pad);
      listY = winY + titH + pad;
      btnX  = listX;
      btnW  = listW;
      btnY  = listY + listH + pad;
      last_winX = winX; last_winY = winY; last_winW = winW; last_winH = winH;

      if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
        ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
        ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
      }
      if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
        ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
      }
      aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
      ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
      ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
    }

    AWINDOWP hWin = aw(&alertbg);
    ACONTROLP menu1 = acmenu(hWin, listX, listY, listW, listH, 6);
    if (aui_is_m3()) {
      acmenu_set_m3_colors(menu1, acfg_var.dialogbg, acfg_var.controlbg);
    }
    int i;
    for (i = 0; i < count; i++) {
      char tbuf[128];
      if (i == active_idx) {
        snprintf(tbuf, sizeof(tbuf), "<b>%s  • Active</b>", titles[i]);
      }
      else {
        snprintf(tbuf, sizeof(tbuf), "%s", titles[i]);
      }
      acmenu_add(menu1, tbuf, (char *) descs[i], "");
    }
    acmenu_set_active_index(menu1, active_idx);
    acmenu_setscroll(menu1, saved_scroll);
    ACONTROLP donebtn = acbutton(hWin, btnX, btnY, btnW, btnH, "Done", 0, 5);
    aw_show_ex2(hWin, first_show ? 5 : 4, 0, 0, agw(), agh(), donebtn);
    first_show = 0;

    byte ondispatch = 1;
    while (ondispatch) {
      dword msg = aw_dispatch(hWin);
      switch (aw_gm(msg)) {
        case 6: {
          int sel = acmenu_getselectedindex(menu1);
          saved_scroll = acmenu_getscroll(menu1);
          if (sel >= 0 && sel < count) {
            active_idx = sel;
            if (apply_fn) {
              apply_fn(sel, ctx);
              aui_sync_theme_and_font();
              any_applied = 1;
            }
          }
          ondispatch = 0; /* Rebuild dialog immediately with new live look! */
        } break;
        case 5:
          stay_open = 0;
          ondispatch = 0;
          break;
      }
    }

    aw_destroy(hWin);
    ag_ccanvas(&alertbg);
  }

  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, 0, 0, agw(), agh());
  return any_applied;
}

static void aw_apply_theme_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_theme(ids[pick]);
}

static byte aw_theme_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } known_themes[] = {
    { "amoled",       "AMOLED Modern",  "Pure OLED Black & Material 3 Surfaces" },
    { "dark",         "Material Dark",  "Deep Carbon Slate & Pixel Blue Accent" },
    { "light",        "Material Light", "Clean Daylight Surface & Crisp Dark Ink" },
    { "highcontrast", "High-Contrast",  "WCAG AAA Accessibility (Black, White & Yellow)" },
    { "nord",         "Nord Slate",     "Polar Night Slate & Frost Cyan Accent" },
    { "carbon",       "IBM Carbon",     "IBM Design Language (Gray 100, Blue 60 & Crisp Geometry)" }
  };

  const char * avail_ids[10];
  const char * avail_titles[10];
  const char * avail_descs[10];
  int avail_cnt = 0;
  int active_idx = -1;
  int i;
  for (i = 0; i < (int)(sizeof(known_themes) / sizeof(known_themes[0])); i++) {
    if (aui_theme_exists(known_themes[i].id)) {
      if (strcmp(acfg_var.themename, known_themes[i].id) == 0) {
        active_idx = avail_cnt;
      }
      avail_ids[avail_cnt]    = known_themes[i].id;
      avail_titles[avail_cnt] = known_themes[i].title;
      avail_descs[avail_cnt]  = known_themes[i].desc;
      avail_cnt++;
    }
  }
  return aw_live_picker_loop(parent, "Themes (Live Preview)", avail_titles, avail_descs, avail_cnt, active_idx, 58, aw_apply_theme_cb, (void *) avail_ids);
}

static void aw_apply_accent_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_accent(ids[pick]);
}

static byte aw_accent_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } accents[] = {
    { "default", "Theme Default",    "Use the active theme's native highlight colors" },
    { "blue",    "Pixel Blue",       "#3B82F6 — Modern Material You Blue" },
    { "mono",    "Monochrome White", "#EAEAEA — Crisp High-Contrast Silver/White" },
    { "emerald", "Emerald Green",    "#10B981 — Vibrant Material Emerald" },
    { "crimson", "Crimson Red",      "#EF4444 — Bold Red Accent" },
    { "amber",   "Warm Amber",       "#F59E0B — Golden Amber Highlight" },
    { "violet",  "Electric Violet",  "#8B5CF6 — Deep Material You Purple" },
    { "cyan",    "Ice Cyan",         "#06B6D4 — Cool Cyan Highlight" }
  };
  int cnt = (int)(sizeof(accents) / sizeof(accents[0]));
  const char * ids[10];
  const char * titles[10];
  const char * descs[10];
  const char * cur = aui_get_user_accent();
  int active_idx = 0;
  int i;
  for (i = 0; i < cnt; i++) {
    ids[i]    = accents[i].id;
    titles[i] = accents[i].title;
    descs[i]  = accents[i].desc;
    if (cur && strcmp(cur, accents[i].id) == 0) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Accent Color (Live Preview)", titles, descs, cnt, active_idx, 58, aw_apply_accent_cb, (void *) ids);
}

typedef struct {
  const char ** ids;
  const char ** files;
} AW_FONT_CTX;

static void aw_apply_font_cb(int pick, void * ctx) {
  AW_FONT_CTX * fc = (AW_FONT_CTX *) ctx;
  aui_set_user_font(fc->ids[pick], fc->files[pick]);
}

static byte aw_font_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * file;
    const char * title;
    const char * desc;
  } known_fonts[] = {
    { "googlesans",      "GoogleSans-Regular.ttf",      "Google Sans",       "Modern Sans by Google (Default)" },
    { "roboto",          "Roboto-Regular.ttf",          "Roboto",            "Classic Android System Font" },
    { "inter",           "Inter-Regular.ttf",           "Inter",             "Clean High-Legibility UI Font" },
    { "plusjakartasans", "PlusJakartaSans-Regular.ttf", "Plus Jakarta Sans", "Geometric Modern Display Sans" },
    { "outfit",          "Outfit-Regular.ttf",          "Outfit",            "Minimalist Geometric Sans" },
    { "ubuntu",          "Ubuntu-Regular.ttf",          "Ubuntu",            "Humanist Sans by Canonical" },
    { "jetbrainsmono",   "JetBrainsMono-Regular.ttf",   "JetBrains Mono",    "Developer Monospace Font" }
  };

  const char * avail_ids[8];
  const char * avail_files[8];
  const char * avail_titles[8];
  const char * avail_descs[8];
  int avail_cnt = 0;
  int active_idx = -1;
  const char * cur_font = aui_get_user_font();
  int i;
  for (i = 0; i < (int)(sizeof(known_fonts) / sizeof(known_fonts[0])); i++) {
    if (aui_font_exists(known_fonts[i].file)) {
      if (cur_font && strcmp(cur_font, known_fonts[i].id) == 0) {
        active_idx = avail_cnt;
      }
      avail_ids[avail_cnt]    = known_fonts[i].id;
      avail_files[avail_cnt]  = known_fonts[i].file;
      avail_titles[avail_cnt] = known_fonts[i].title;
      avail_descs[avail_cnt]  = known_fonts[i].desc;
      avail_cnt++;
    }
  }
  AW_FONT_CTX fctx = { avail_ids, avail_files };
  return aw_live_picker_loop(parent, "Fonts (Live Preview)", avail_titles, avail_descs, avail_cnt, active_idx, 56, aw_apply_font_cb, &fctx);
}

static void aw_apply_ui_scale_cb(int pick, void * ctx) {
  const int * pcts = (const int *) ctx;
  ani_settings_set_ui_scale(pcts[pick]);
}

static byte aw_ui_scale_dialog(AWINDOWP parent) {
  static const struct {
    int pct;
    const char * name;
    const char * note;
  } presets[] = {
    { 75,  "Compact (75%)",      "Denser layout with extra screen space" },
    { 85,  "Small (85%)",        "Slightly smaller controls and spacing" },
    { 100, "Balanced (Default)", "Auto-tuned for your display" },
    { 118, "Large (118%)",       "Comfortable larger buttons and padding" },
    { 135, "Extra Large (135%)", "Big high-legibility layout" },
    { 160, "Max (160%)",         "Classic oversized tablet/phone scaling" }
  };
  int cnt = (int)(sizeof(presets) / sizeof(presets[0]));
  int pcts[8];
  char tbufs[8][64];
  char dbufs[8][96];
  const char * titles[8];
  const char * descs[8];
  int cur = ani_settings_get_ui_scale();
  int active_idx = 2;
  int i;
  for (i = 0; i < cnt; i++) {
    pcts[i] = presets[i].pct;
    snprintf(tbufs[i], sizeof(tbufs[i]), "%s", presets[i].name);
    snprintf(dbufs[i], sizeof(dbufs[i]), "%s (%ddp)", presets[i].note, ag_calc_scaled_dp(presets[i].pct));
    titles[i] = tbufs[i];
    descs[i]  = dbufs[i];
    if (cur == presets[i].pct) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "UI Scale / DPI (Live)", titles, descs, cnt, active_idx, 52, aw_apply_ui_scale_cb, (void *) pcts);
}

static void aw_apply_font_scale_cb(int pick, void * ctx) {
  const int * pcts = (const int *) ctx;
  ani_settings_set_font_scale(pcts[pick]);
}

static byte aw_font_scale_dialog(AWINDOWP parent) {
  static const struct {
    int pct;
    const char * title;
    const char * desc;
  } presets[] = {
    { 80,  "Compact (80%)",           "Smaller dense text for maximum content" },
    { 90,  "Small (90%)",             "Slightly tighter body & header text" },
    { 100, "Balanced (Default 100%)", "Recommended default font sizing" },
    { 112, "Large (112%)",            "Slightly larger comfortable reading" },
    { 125, "Extra Large (125%)",      "High-visibility larger text" },
    { 140, "Huge (140%)",             "Maximum accessibility text size" }
  };
  int cnt = (int)(sizeof(presets) / sizeof(presets[0]));
  int pcts[8];
  const char * titles[8];
  const char * descs[8];
  int cur = ani_settings_get_font_scale();
  int active_idx = 2;
  int i;
  for (i = 0; i < cnt; i++) {
    pcts[i]   = presets[i].pct;
    titles[i] = presets[i].title;
    descs[i]  = presets[i].desc;
    if (cur == presets[i].pct) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Font Size (Live)", titles, descs, cnt, active_idx, 52, aw_apply_font_scale_cb, (void *) pcts);
}

static void aw_apply_transition_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  aui_set_user_transition(ids[pick]);
}

static byte aw_transition_dialog(AWINDOWP parent) {
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } styles[] = {
    { "fade",  "Fade",           "Ultra-clean 60-120Hz smooth crossfade (Default)" },
    { "slide", "Slide",          "Classic smooth horizontal slide" },
    { "stack", "Stack",          "Depth card stack with scale & overlay" },
    { "zoom",  "Zoom",           "Modern Material-style zoom & fade transition" },
    { "none",  "None (Instant)", "Disable animations for instant screen switching" }
  };
  int cnt = (int)(sizeof(styles) / sizeof(styles[0]));
  const char * ids[8];
  const char * titles[8];
  const char * descs[8];
  const char * cur_tr = aui_get_user_transition();
  int active_idx = 0;
  int i;
  for (i = 0; i < cnt; i++) {
    ids[i]    = styles[i].id;
    titles[i] = styles[i].title;
    descs[i]  = styles[i].desc;
    if (cur_tr && strcmp(cur_tr, styles[i].id) == 0) {
      active_idx = i;
    }
  }
  return aw_live_picker_loop(parent, "Transitions (Live)", titles, descs, cnt, active_idx, 48, aw_apply_transition_cb, (void *) ids);
}

static const char * aw_sound_pack_display_name(void) {
  if (!ani_settings_get_sound()) return "Silent (Off)";
  const char * id = ani_settings_get_sound_pack();
  if (!id || strcmp(id, "ani") == 0)    return "AROMA-Next";
  if (strcmp(id, "google") == 0)        return "Google Pixel";
  if (strcmp(id, "miui") == 0)          return "MIUI Nature";
  if (strcmp(id, "razer") == 0)         return "Razer Gaming";
  if (strcmp(id, "retro") == 0)         return "Console Retro";
  return id;
}

static void aw_apply_sound_pack_cb(int pick, void * ctx) {
  const char ** ids = (const char **) ctx;
  ani_settings_set_sound_pack(ids[pick]);
  if (strcmp(ids[pick], "silent") != 0) {
    ani_audio_reprobe_now();
    ani_audio_preview_pack(ids[pick]);
  }
}

static byte aw_sound_pack_dialog(AWINDOWP parent) {
  byte audio_ok = ani_audio_reprobe_now();
  static const struct {
    const char * id;
    const char * title;
    const char * desc;
  } packs[] = {
    { "ani",    "AROMA-Next (Default)", "Original glass-marimba & warm Material You tones" },
    { "google", "Google Pixel",         "Crisp Material You Pixel system UI sounds" },
    { "miui",   "MIUI Nature",          "Organic water-drop & marimba MIUI UI sounds" },
    { "razer",  "Razer Gaming",         "Sleek metallic & tactile Razer Phone UI sounds" },
    { "retro",  "Console Retro",        "Cozy handheld & console menu chimes" },
    { "silent", "Silent (Off)",         "Mute all UI sounds" }
  };

  const char * avail_ids[8];
  const char * avail_titles[8];
  const char * avail_descs[8];
  int cnt = 0;
  int active_idx = 0;
  const char * cur = ani_settings_get_sound() ? ani_settings_get_sound_pack() : "silent";
  int i;
  for (i = 0; i < (int)(sizeof(packs) / sizeof(packs[0])); i++) {
    if (strcmp(packs[i].id, "ani") != 0 && strcmp(packs[i].id, "silent") != 0 &&
        !ani_sound_pack_exists(packs[i].id)) {
      continue;
    }
    if (cur && strcmp(cur, packs[i].id) == 0) {
      active_idx = cnt;
    }
    avail_ids[cnt]    = packs[i].id;
    avail_titles[cnt] = packs[i].title;
    avail_descs[cnt]  = packs[i].desc;
    cnt++;
  }
  const char * hdr = audio_ok ? "Sound Pack (Tap to Preview)"
                              : "Sound Pack (Plug USB-C Audio / No Card)";
  return aw_live_picker_loop(parent, hdr, avail_titles, avail_descs, cnt, active_idx, 52, aw_apply_sound_pack_cb, (void *) avail_ids);
}

void aw_draw_bottom_sheet_bg(CANVAS * cv, int winX, int winY, int winW, int winH) {
  if (aui_is_m3()) {
    int r = agdp() * 10;
    int bx = (winX > 0) ? (winX - 1) : winX;
    int bw = (winX > 0) ? (winW + 2) : winW;
    ag_roundgrad_ex(cv, bx, winY - 1, bw, winH + 1, acfg_var.border, acfg_var.border, r, 1, 1, 0, 0);
    ag_roundgrad_ex(cv, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, r, 1, 1, 0, 0);
    /* Material 3 centered drag-handle pill */
    int hw = agdp() * 24;
    int hh = max(agdp() * 2, 4);
    int hx = winX + ((winW - hw) / 2);
    int hy = winY + (agdp() * 4);
    ag_roundgrad(cv, hx, hy, hw, hh, acfg_var.border, acfg_var.border, hh / 2);
  }
  else {
    ag_roundgrad_ex(cv, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, 0, 1, 1, 0, 0);
    ag_roundgrad_ex(cv, winX, winY, winW, winH, acfg_var.navbg, acfg_var.navbg_g, 0, 1, 1, 0, 0);
  }
}

static void aw_brightness_dialog(AWINDOWP parent) {
  if (!ani_brightness_available()) return;

  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 2;
  ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);

  int pad    = agdp() * 5;
  int winW   = aw_modal_width(pad, 210);
  int titH   = ag_fontheight(1) + (pad * 2);
  int cardH  = ag_fontheight(1) + ag_fontheight(0) + (agdp() * 34);
  int btnH   = agdp() * 20;
  int winH   = titH + cardH + (btnH * 2) + (pad * 5);
  if (winH > agh() - (pad * 2)) {
    pad   = agdp() * 3;
    titH  = ag_fontheight(1) + (pad * 2);
    cardH = ag_fontheight(1) + ag_fontheight(0) + (agdp() * 24);
    btnH  = agdp() * 16;
    winH  = titH + cardH + (btnH * 2) + (pad * 5);
  }
  int winX   = (agw() - winW) / 2;
  int winY   = (agh() - winH) / 2;
  int inX    = winX + pad;
  int inW    = winW - (pad * 2);

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  aw_draw_bottom_sheet_bg(&bg, winX, winY, winW, winH);
  ag_text(&bg, inW, inX, winY + pad, "Screen Brightness (5% min)", acfg_var.dialogfg, 1);

  int cur_pct = ani_brightness_get_pct();
  AWINDOWP hWin = aw(&bg);
  int sldY = winY + titH + pad;
  ACONTROLP sld = acslider(hWin, inX, sldY, inW, cardH, 5, 100, 5, cur_pct, "%");

  int stepY = sldY + cardH + pad;
  int halfW = (inW - pad) / 2;
  acbutton(hWin, inX,               stepY, halfW, btnH, "- 5%", 0, 31);
  acbutton(hWin, inX + halfW + pad, stepY, halfW, btnH, "+ 5%", 0, 32);

  int doneY = stepY + btnH + pad;
  ACONTROLP okbtn = acbutton(hWin, inX, doneY, inW, btnH, "Done", 0, 5);
  aw_show_ex(hWin, 4, 0, okbtn);

  int last_applied = cur_pct;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);
    if (m == 31) {
      acslider_step(sld, -1);
      aw_draw(hWin);
    } else if (m == 32) {
      acslider_step(sld, 1);
      aw_draw(hWin);
    } else if (m == 5 || m == 6) {
      ondispatch = 0;
    }
    int now_pct = acslider_getvalue(sld);
    if (now_pct != last_applied) {
      ani_brightness_set_pct(now_pct);
      last_applied = now_pct;
    }
  }
  ani_brightness_set_pct(acslider_getvalue(sld));

  aw_destroy(hWin);
  ag_ccanvas(&bg);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);
}

static void aw_presets_submenu(AWINDOWP parent) {
  CANVAS * tmpc = aw_muteparent(parent);
  on_dialog_window = 2;
  ag_rectopa(agc(), 0, 0, agw(), agh(), AG_COLOR_BLACK, 180);

  int item_cnt = 3;
  int btnH   = agdp() * 20;
  int pad    = aui_is_m3() ? (agdp() * 5) : (agdp() * 2);
  int topPad = aui_is_m3() ? (agdp() * 10) : (agdp() * 2);
  int vpad   = aui_is_m3() ? (agdp() * 3) : (agdp() * 1);
  int winH   = topPad + ((btnH + vpad) * item_cnt) + pad;
  aw_clamp_sheet_layout(item_cnt, &topPad, &pad, &vpad, &btnH, &winH);
  int winW   = aw_modal_width(0, 240);
  int winX   = (agw() - winW) / 2;
  int winY   = agh() - winH;
  int btnY   = winY + topPad;
  int btnX   = winX + pad;
  int btnW   = winW - (pad * 2);

  CANVAS bg;
  ag_canvas(&bg, agw(), agh());
  ag_draw(&bg, agc(), 0, 0);
  aw_draw_bottom_sheet_bg(&bg, winX, winY, winW, winH);

  AWINDOWP hWin = aw(&bg);
  acbutton(hWin, btnX, btnY + ((btnH + vpad) * 0), btnW, btnH, "Save Current Preset (.anipreset)", 0, 21);
  acbutton(hWin, btnX, btnY + ((btnH + vpad) * 1), btnW, btnH, "Load Saved Preset (.anipreset)",   0, 22);
  ACONTROLP backbtn = acbutton(hWin, btnX, btnY + ((btnH + vpad) * 2), btnW, btnH, "Back", 0, 5);
  aw_show_ex(hWin, 1, winY - 1, backbtn);

  byte pick = 0;
  byte ondispatch = 1;
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    byte m = aw_gm(msg);
    if (m == 5)  { ondispatch = 0; }
    if (m == 21) { pick = 1; ondispatch = 0; }
    if (m == 22) { pick = 2; ondispatch = 0; }
  }
  aw_destroy(hWin);
  ag_ccanvas(&bg);
  on_dialog_window = 0;
  aw_unmuteparent(parent, tmpc);

  char path[420] = {0};
  char msgbuf[640];
  if (pick == 1) {
    int n = ani_preset_save("default", path, sizeof(path));
    if (n >= 0) {
      snprintf(msgbuf, sizeof(msgbuf),
               "Saved <b>%d</b> option(s) to:\n\n%s\n\nCompatible with both Touch GUI Reload and BOOTMODE=1 --preset!",
               n, path);
      aw_alert(parent, "Preset Saved", msgbuf, "@confirm", NULL);
    } else {
      aw_alert(parent, "Save Failed", "Could not write preset file (storage may be encrypted or read-only).", "@alert", NULL);
    }
  } else if (pick == 2) {
    int n = ani_preset_load("default", path, sizeof(path));
    if (n > 0) {
      snprintf(msgbuf, sizeof(msgbuf),
               "Loaded <b>%d</b> option(s) from:\n\n%s\n\nWizard controls will restore these saved choices automatically.",
               n, path);
      aw_alert(parent, "Preset Loaded", msgbuf, "@confirm", NULL);
    } else {
      aw_alert(parent, "No Saved Preset", "No saved .anipreset file was found for this project yet.", "@info", NULL);
    }
  }
}

/* ---- Unified Android 16/17 Material 3 Settings Hub (replaces nested 3-Dot + Appearance lists) ---- */

#define ASET_ACT_NONE       0
#define ASET_ACT_CLOSE      1
#define ASET_ACT_BRIGHTNESS 2
#define ASET_ACT_SOUND      3
#define ASET_ACT_HAPTICS    4
#define ASET_ACT_ROTATE     5
#define ASET_ACT_THEME      6
#define ASET_ACT_ACCENT     7
#define ASET_ACT_FONT       8
#define ASET_ACT_UISCALE    9
#define ASET_ACT_FONTSIZE   10
#define ASET_ACT_TRANS      11
#define ASET_ACT_ANF        12
#define ASET_ACT_PRESETS    13
#define ASET_ACT_LANG       14
#define ASET_ACT_ABOUT      15
#define ASET_ACT_QUIT       16
#define ASET_ACT_ICONPACK   17

static const char * aw_language_display_name(const char * code) {
  if (!code || !code[0] || strcmp(code, "en") == 0) return "English (EN)";
  if (strcmp(code, "de") == 0) return "Deutsch (DE)";
  if (strcmp(code, "es") == 0) return "Espanol (ES)";
  if (strcmp(code, "fr") == 0) return "Francais (FR)";
  if (strcmp(code, "it") == 0) return "Italiano (IT)";
  if (strcmp(code, "pt") == 0) return "Portugues (PT)";
  if (strcmp(code, "ru") == 0) return "Russian (RU)";
  if (strcmp(code, "id") == 0) return "Indonesia (ID)";
  return code;
}

static void aw_apply_language_cb(int idx, void * ctx) {
  const char ** codes = (const char **) ctx;
  ani_settings_set_lang(codes[idx]);
}

static byte aw_language_dialog(AWINDOWP parent) {
  static const char * codes[8] = { "en", "de", "es", "fr", "it", "pt", "ru", "id" };
  static const char * titles[8] = {
    "English (EN)",
    "Deutsch (DE)",
    "Español (ES)",
    "Français (FR)",
    "Italiano (IT)",
    "Português (PT)",
    "Русский (RU)",
    "Bahasa Indonesia (ID)"
  };
  static const char * descs[8] = {
    "Default system localization (.lang.json)",
    "Deutsche Benutzeroberfläche (.lang.json)",
    "Interfaz en español (.lang.json)",
    "Interface en français (.lang.json)",
    "Interfaccia in italiano (.lang.json)",
    "Interface em português (.lang.json)",
    "Русский интерфейс (.lang.json)",
    "Antarmuka Bahasa Indonesia (.lang.json)"
  };
  const char * cur = ani_settings_get_lang();
  int active_idx = 0;
  int i;
  for (i = 0; i < 8; i++) {
    if (cur && strcmp(cur, codes[i]) == 0) active_idx = i;
  }
  return aw_live_picker_loop(parent, ani_tr("appearance.language", "Language"),
                             titles, descs, 8, active_idx, 52,
                             aw_apply_language_cb, (void *) codes);
}

static const char * aw_icon_pack_display_name(const char * id) {
  if (!id || !id[0] || strcmp(id, "auto") == 0) return "Auto (Matches Theme)";
  if (strcmp(id, "material3") == 0) return "Material 3 Expressive";
  if (strcmp(id, "material2") == 0) return "Material 2 Classic";
  if (strcmp(id, "carbon") == 0)    return "IBM Design Icons";
  return id;
}

static void aw_apply_icon_pack_cb(int idx, void * ctx) {
  const char ** ids = (const char **) ctx;
  ani_settings_set_icon_pack(ids[idx]);
  aui_release_cached_icons();
}

static byte aw_icon_pack_dialog(AWINDOWP parent) {
  static const char * ids[4] = { "auto", "material3", "material2", "carbon" };
  static const char * titles[4] = {
    "Auto (Matches Theme)",
    "Material 3 Expressive",
    "Material 2 Classic",
    "IBM Design Icons"
  };
  static const char * descs[4] = {
    "IBM Design Icons on Carbon theme, Material 3 on Material themes",
    "Accent-tinted squircle tonal containers & smooth modern vector glyphs",
    "Classic bold Accent-filled badges with crisp high-contrast symbols",
    "IBM Design Language 0px architectural tiles & thin-stroke pictograms"
  };
  const char * cur = ani_settings_get_icon_pack();
  int active_idx = 0;
  int i;
  for (i = 0; i < 4; i++) {
    if (cur && strcmp(cur, ids[i]) == 0) active_idx = i;
  }
  return aw_live_picker_loop(parent, "Icon Pack (Live Vector)", titles, descs, 4, active_idx, 56,
                             aw_apply_icon_pack_cb, (void *) ids);
}

typedef struct {
  int   x, y, w, h;   /* Content-space coordinates (relative to scroll area origin) */
  byte  kind;         /* 0=quick_tile, 1=section_hdr, 2=group_card_bg, 3=row */
  byte  action;
  byte  active;       /* 1 = accent-tinted ON state for quick tiles */
  byte  danger;       /* 1 = red warning text (Quit) */
  byte  divider;      /* 1 = draw hairline divider at bottom of row */
  char  title[96];
  char  sub[96];
} ASET_ITEM;

#define ASET_MAX_ITEMS 40

static void aset_add_group_rows(ASET_ITEM * items, int * cnt, int x, int * y, int w,
                                const char * sec_hdr,
                                const char ** titles, const char ** subs,
                                const byte * acts, const byte * dangers, int rcnt,
                                int rowH, int pad) {
  if (rcnt <= 0) return;
  int hdrH = ag_fontheight(0) + (agdp() * 2);
  if (*cnt < ASET_MAX_ITEMS) {
    ASET_ITEM * h = &items[(*cnt)++];
    memset(h, 0, sizeof(*h));
    h->x = x + (agdp() * 2); h->y = *y; h->w = w - (agdp() * 4); h->h = hdrH;
    h->kind = 1;
    snprintf(h->title, sizeof(h->title), "%s", sec_hdr);
  }
  *y += hdrH + agdp();

  int cardY = *y;
  int cardH = rowH * rcnt;
  if (*cnt < ASET_MAX_ITEMS) {
    ASET_ITEM * bg = &items[(*cnt)++];
    memset(bg, 0, sizeof(*bg));
    bg->x = x; bg->y = cardY; bg->w = w; bg->h = cardH;
    bg->kind = 2;
  }

  int i;
  for (i = 0; i < rcnt && *cnt < ASET_MAX_ITEMS; i++) {
    ASET_ITEM * r = &items[(*cnt)++];
    memset(r, 0, sizeof(*r));
    r->x = x; r->y = cardY + (i * rowH); r->w = w; r->h = rowH;
    r->kind    = 3;
    r->action  = acts[i];
    r->danger  = dangers ? dangers[i] : 0;
    r->divider = (i + 1 < rcnt) ? 1 : 0;
    snprintf(r->title, sizeof(r->title), "%s", titles[i]);
    snprintf(r->sub,   sizeof(r->sub),   "%s", subs[i]);
  }
  *y = cardY + cardH + pad;
}

static byte aw_android_settings_hub(AWINDOWP parent) {
  byte any_changed = 0;
  byte keep_hub    = 1;
  byte in_fm       = afm_is_active();
  int  saved_scroll = 0;

  while (keep_hub) {
    CANVAS * tmpc = aw_muteparent(parent);
    on_dialog_window = 2;

    byte has_bl   = ani_brightness_available();
    byte has_hap  = ani_haptics_available();
    byte has_snd  = ani_audio_reprobe_now();
    byte landscape = (agw() > agh() && agw() >= agdp() * 200) ? 1 : 0;
    byte sharp_ui  = (acfg_var.btnroundsz <= 2) ? 1 : 0;

    int sbH    = aui_statusbar_height();
    int pad    = agdp() * 4;
    int colGap = agdp() * 4;
    int cardR  = sharp_ui ? max(agdp(), 2) : (agdp() * 6);
    int tileR  = sharp_ui ? max(agdp(), 2) : (agdp() * 4);
    int grpR   = sharp_ui ? max(agdp(), 2) : (agdp() * 4);

    int winW   = aw_modal_width(pad, landscape ? 310 : 250);
    int inW    = winW - (pad * 2);
    int hdrH   = max(ag_fontheight(1) + ag_fontheight(0) + (agdp() * 5), agdp() * 20);
    int tileH  = max((ag_fontheight(0) * 2) + (agdp() * 7), agdp() * 19);
    int rowH   = max((ag_fontheight(0) * 2) + (agdp() * 6), agdp() * 17);

    /* Prepare dynamic live value strings */
    int cur_rot   = ani_settings_get_touch_rot();
    int cur_scale = ani_settings_get_ui_scale();
    int cur_fsize = ani_settings_get_font_scale();
    const char * cur_lang = ani_settings_get_lang();

    char v_bl[48], v_snd[64], v_hap[32], v_rot[48];
    char v_theme[64], v_accent[64], v_icopack[64], v_font[64], v_scale[64], v_fsize[48], v_trans[64], v_lang[48], v_about[64];

    snprintf(v_bl, sizeof(v_bl), "%d%%", ani_brightness_get_pct());
    snprintf(v_snd, sizeof(v_snd), has_snd ? "%s" : "%s (No Card)", aw_sound_pack_display_name());
    snprintf(v_hap, sizeof(v_hap), "%s", ani_settings_get_haptics() ? "ON" : "OFF");
    snprintf(v_rot, sizeof(v_rot), "%s",
             (cur_rot == 90) ? "90 deg" : (cur_rot == 180) ? "180 deg" : (cur_rot == 270) ? "270 deg" : "0 deg");

    snprintf(v_theme,   sizeof(v_theme),   "%s", aw_theme_display_name(acfg_var.themename));
    snprintf(v_accent,  sizeof(v_accent),  "%s", aw_accent_display_name(aui_get_user_accent()));
    snprintf(v_icopack, sizeof(v_icopack), "%s", aw_icon_pack_display_name(ani_settings_get_icon_pack()));
    snprintf(v_font,    sizeof(v_font),    "%s", aw_font_display_name(aui_get_user_font()));
    if (cur_scale == 100) snprintf(v_scale, sizeof(v_scale), "Balanced (%ddp)", agdp());
    else snprintf(v_scale, sizeof(v_scale), "%d%% (%ddp)", cur_scale, agdp());
    if (cur_fsize == 100) snprintf(v_fsize, sizeof(v_fsize), "Balanced (100%%)");
    else snprintf(v_fsize, sizeof(v_fsize), "%d%%", cur_fsize);
    snprintf(v_trans,  sizeof(v_trans),  "%s", aw_transition_display_name(aui_get_user_transition()));
    snprintf(v_lang,   sizeof(v_lang),   "%s", aw_language_display_name(cur_lang));
    snprintf(v_about,  sizeof(v_about),  "V%s  •  Display & Hardware Info", AROMA_VERSION);

    /* Build layout items in content space */
    ASET_ITEM items[ASET_MAX_ITEMS];
    int item_cnt = 0;

    int colW = landscape ? ((inW - colGap) / 2) : inW;
    int lx = 0, ly = agdp() * 2;
    int rx = landscape ? (colW + colGap) : 0;
    int ry = agdp() * 2;

    /* 2x2 Quick-Tiles Grid: Brightness | Language (1-tap) / Haptics (1-tap) | Rotation (1-tap) */
    struct { const char * t; const char * s; byte act; byte on; } qtiles[4];
    int qcnt = 0;
    if (has_bl) {
      qtiles[qcnt].t = ani_tr("appearance.brightness", "Brightness");
      qtiles[qcnt].s = v_bl;
      qtiles[qcnt].act = ASET_ACT_BRIGHTNESS;
      qtiles[qcnt].on = 1;
      qcnt++;
    }
    qtiles[qcnt].t = ani_tr("appearance.language", "Language");
    qtiles[qcnt].s = v_lang;
    qtiles[qcnt].act = ASET_ACT_LANG;
    qtiles[qcnt].on = 1;
    qcnt++;
    if (has_hap) {
      qtiles[qcnt].t = ani_tr("appearance.haptics", "Haptics");
      qtiles[qcnt].s = v_hap;
      qtiles[qcnt].act = ASET_ACT_HAPTICS;
      qtiles[qcnt].on = ani_settings_get_haptics() ? 1 : 0;
      qcnt++;
    }
    qtiles[qcnt].t = ani_tr("appearance.rotation", "Rotation");
    qtiles[qcnt].s = v_rot;
    qtiles[qcnt].act = ASET_ACT_ROTATE;
    qtiles[qcnt].on = (cur_rot != 0) ? 1 : 0;
    qcnt++;

    int qgap = agdp() * 2;
    int qw   = (colW - qgap) / 2;
    int qi;
    for (qi = 0; qi < qcnt && item_cnt < ASET_MAX_ITEMS; qi++) {
      int r = qi / 2;
      int c = qi % 2;
      ASET_ITEM * q = &items[item_cnt++];
      memset(q, 0, sizeof(*q));
      q->x = lx + c * (qw + qgap);
      q->y = ly + r * (tileH + qgap);
      q->w = (qi == qcnt - 1 && (qcnt % 2) == 1) ? colW : qw;
      q->h = tileH;
      q->kind   = 0;
      q->action = qtiles[qi].act;
      q->active = qtiles[qi].on;
      snprintf(q->title, sizeof(q->title), "%s", qtiles[qi].t);
      snprintf(q->sub,   sizeof(q->sub),   "%s", qtiles[qi].s);
    }
    ly += ((qcnt + 1) / 2) * (tileH + qgap) + (agdp() * 2);

    /* Section 1: APPEARANCE (includes Icon Pack & Sound Pack) */
    const char * app_t[8] = {
      ani_tr("appearance.theme",      "Theme"),
      ani_tr("appearance.accent",     "Accent Color"),
      ani_tr("appearance.icon_pack",  "Icon Pack"),
      ani_tr("appearance.font",       "Font"),
      ani_tr("appearance.ui_scale",   "UI Scale (DPI)"),
      ani_tr("appearance.font_size",  "Font Size"),
      ani_tr("appearance.sound_pack", "Sound Pack"),
      ani_tr("appearance.transition", "Transitions")
    };
    const char * app_s[8] = { v_theme, v_accent, v_icopack, v_font, v_scale, v_fsize, v_snd, v_trans };
    const byte   app_a[8] = { ASET_ACT_THEME, ASET_ACT_ACCENT, ASET_ACT_ICONPACK, ASET_ACT_FONT,
                              ASET_ACT_UISCALE, ASET_ACT_FONTSIZE, ASET_ACT_SOUND, ASET_ACT_TRANS };
    if (landscape) {
      aset_add_group_rows(items, &item_cnt, rx, &ry, colW,
                          ani_tr("settings.sec_appearance", "APPEARANCE"),
                          app_t, app_s, app_a, NULL, 8, rowH, pad);
    }
    else {
      aset_add_group_rows(items, &item_cnt, lx, &ly, colW,
                          ani_tr("settings.sec_appearance", "APPEARANCE"),
                          app_t, app_s, app_a, NULL, 8, rowH, pad);
    }

    /* Section 2: TOOLS */
    if (!in_fm) {
      const char * tls_t[2] = {
        ani_tr("menu.filemanager", "Filemanager & Rescue (ANF)"),
        ani_tr("menu.presets",     "Presets (.anipreset)")
      };
      const char * tls_s[2] = {
        "Modules, Bootloop-Saver, 1-Tap Rollback",
        "Save or load installer configuration"
      };
      const byte tls_a[2] = { ASET_ACT_ANF, ASET_ACT_PRESETS };
      aset_add_group_rows(items, &item_cnt, lx, &ly, colW,
                          ani_tr("settings.sec_tools", "TOOLS"),
                          tls_t, tls_s, tls_a, NULL, 2, rowH, pad);
    }

    /* Section 3: INSTALLER */
    const char * ins_t[2] = {
      ani_tr("menu.about", "About AROMA-Next"),
      ani_tr("menu.quit",  "Quit Installation")
    };
    const char * ins_s[2] = { v_about, "Exit cleanly to Android / Recovery" };
    const byte   ins_a[2] = { ASET_ACT_ABOUT, ASET_ACT_QUIT };
    const byte   ins_d[2] = { 0, 1 };
    aset_add_group_rows(items, &item_cnt, lx, &ly, colW,
                        ani_tr("settings.sec_installer", "INSTALLER"),
                        ins_t, ins_s, ins_a, ins_d, 2, rowH, agdp() * 2);

    int contentH = landscape ? max(ly, ry) : ly;
    int maxWinH  = agh() - sbH - (pad * 2);
    int winH     = min(hdrH + contentH + (pad * 2), maxWinH);
    if (winH < hdrH + agdp() * 32) winH = min(hdrH + agdp() * 32, maxWinH);
    int winX     = (agw() - winW) / 2;
    int winY     = sbH + ((agh() - sbH - winH) / 2);
    if (winY < sbH + agdp() * 2) winY = sbH + agdp() * 2;

    int vpX      = winX + pad;
    int vpY      = winY + hdrH + agdp();
    int vpW      = inW;
    int vpH      = max(winH - hdrH - (pad + agdp()), agdp() * 20);
    int maxScroll = max(contentH - vpH, 0);
    if (saved_scroll > maxScroll) saved_scroll = maxScroll;
    if (saved_scroll < 0) saved_scroll = 0;

    /* Close pill button geometry in sticky header */
    int clsSz = min(hdrH - (agdp() * 4), agdp() * 14);
    if (clsSz < agdp() * 10) clsSz = agdp() * 10;
    int clsX  = winX + winW - pad - clsSz;
    int clsY  = winY + ((hdrH - clsSz) / 2);

    /* Capture dimmed backdrop once */
    CANVAS backdrop;
    ag_canvas(&backdrop, agw(), agh());
    ag_draw(&backdrop, agc(), 0, 0);
    ag_rectopa(&backdrop, 0, 0, agw(), agh(), AG_COLOR_BLACK, 185);

    /* Draw outer Settings Sheet card shell */
    ag_roundgrad(&backdrop, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, cardR + 1);
    ag_roundgrad(&backdrop, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, cardR);

    /* Sticky Header */
    char slot[16] = "";
    aui_get_slot_suffix(slot, sizeof(slot));
    char hdr_sub[96];
    snprintf(hdr_sub, sizeof(hdr_sub), "AROMA-Next V%s%s%s",
             AROMA_VERSION, slot[0] ? "  •  Slot " : "", slot);
    ag_text(&backdrop, inW - clsSz - pad, winX + pad, winY + (agdp() * 3),
            (char *) ani_tr("settings.title", "Settings"), acfg_var.dialogfg, 1);
    ag_text(&backdrop, inW - clsSz - pad, winX + pad, winY + (agdp() * 3) + ag_fontheight(1) + agdp(),
            hdr_sub, acfg_var.textfg_gray, 0);
    ag_rect(&backdrop, winX + pad, winY + hdrH - 1, inW, 1,
            ag_calculatealpha(acfg_var.dialogbg, acfg_var.border, 130));

    /* Close 'X' pill button */
    int clsR = sharp_ui ? max(agdp(), 2) : (clsSz / 2);
    ag_roundgrad(&backdrop, clsX, clsY, clsSz, clsSz, acfg_var.border, acfg_var.border, clsR);
    ag_roundgrad(&backdrop, clsX + 1, clsY + 1, clsSz - 2, clsSz - 2, acfg_var.controlbg, acfg_var.controlbg, max(clsR - 1, 1));
    int xw = ag_txtwidth("X", 0);
    int xh = ag_fontheight(0);
    ag_text(&backdrop, clsSz, clsX + (clsSz - xw) / 2, clsY + (clsSz - xh) / 2, (char *) "X", acfg_var.controlfg, 0);

    /* Render scrollable body onto offscreen content canvas (clean clipping!) */
    CANVAS content_cv;
    ag_canvas(&content_cv, vpW, max(contentH, vpH));

    CANVAS frame;
    ag_canvas(&frame, agw(), agh());

    int pressed_idx = -1;
    int drag_start_y = 0, drag_start_scroll = 0;
    byte dragging = 0;
    byte picked_action = ASET_ACT_NONE;
    byte dirty = 1;

    while (picked_action == ASET_ACT_NONE) {
      if (dirty) {
        /* Redraw content canvas */
        ag_rect(&content_cv, 0, 0, content_cv.w, content_cv.h, acfg_var.dialogbg);
        int i;
        for (i = 0; i < item_cnt; i++) {
          const ASET_ITEM * it = &items[i];
          byte is_p = (i == pressed_idx) ? 1 : 0;

          if (it->kind == 0) {
            /* Quick-Settings Tile */
            color bg, rim, tfg, sfg;
            if (is_p) {
              bg  = acfg_var.selectbg;
              rim = acfg_var.selectbg;
              tfg = acfg_var.selectfg;
              sfg = acfg_var.selectfg;
            }
            else if (it->active) {
              bg  = ag_calculatealpha(acfg_var.controlbg, acfg_var.selectbg, 50);
              rim = ag_calculatealpha(acfg_var.border, acfg_var.selectbg, 140);
              tfg = acfg_var.controlfg;
              sfg = acfg_var.selectbg;
            }
            else {
              bg  = acfg_var.controlbg;
              rim = acfg_var.border;
              tfg = acfg_var.controlfg;
              sfg = acfg_var.textfg_gray;
            }
            ag_roundgrad(&content_cv, it->x, it->y, it->w, it->h, rim, rim, tileR);
            ag_roundgrad(&content_cv, it->x + 1, it->y + 1, it->w - 2, it->h - 2, bg, bg, max(tileR - 1, 1));
            if (sharp_ui && it->active && !is_p) {
              /* IBM Carbon signature 3px left accent rail on active tiles */
              ag_rect(&content_cv, it->x + 1, it->y + 1, max(agdp() / 2, 3), it->h - 2, acfg_var.selectbg);
            }
            int tx = it->x + (agdp() * 3);
            int tw = max(it->w - (agdp() * 6), agdp() * 10);
            int ty = it->y + ((it->h - (ag_fontheight(0) * 2 + agdp())) / 2);
            ag_text(&content_cv, tw, tx, ty, (char *) it->title, tfg, 0);
            ag_text(&content_cv, tw, tx, ty + ag_fontheight(0) + agdp(), (char *) it->sub, sfg, 0);
          }
          else if (it->kind == 1) {
            /* Section Header (Android accent uppercase label) */
            ag_text(&content_cv, it->w, it->x, it->y + agdp(), (char *) it->title, acfg_var.selectbg, 0);
          }
          else if (it->kind == 2) {
            /* Grouped Card Container */
            ag_roundgrad(&content_cv, it->x, it->y, it->w, it->h, acfg_var.border, acfg_var.border, grpR);
            ag_roundgrad(&content_cv, it->x + 1, it->y + 1, it->w - 2, it->h - 2,
                         acfg_var.controlbg, acfg_var.controlbg, max(grpR - 1, 1));
          }
          else if (it->kind == 3) {
            /* Settings Row inside Grouped Card */
            if (is_p) {
              color hi = ag_calculatealpha(acfg_var.controlbg, acfg_var.selectbg, 65);
              ag_roundgrad(&content_cv, it->x + 2, it->y + 2, it->w - 4, it->h - 4, hi, hi, max(grpR - 2, 1));
            }
            int rx0 = it->x + (agdp() * 4);
            int chevW = ag_txtwidth(">", 0);
            int txtW = max(it->w - (agdp() * 10) - chevW, agdp() * 20);
            int ry0 = it->y + ((it->h - (ag_fontheight(0) * 2 + agdp())) / 2);
            color tcol = it->danger ? ag_rgb(239, 83, 80) : acfg_var.controlfg;
            color scol = it->danger ? ag_calculatealpha(ag_rgb(239, 83, 80), acfg_var.textfg_gray, 110) : acfg_var.textfg_gray;
            ag_text(&content_cv, txtW, rx0, ry0, (char *) it->title, tcol, 0);
            ag_text(&content_cv, txtW, rx0, ry0 + ag_fontheight(0) + agdp(), (char *) it->sub, scol, 0);
            ag_text(&content_cv, chevW + agdp(), it->x + it->w - (agdp() * 4) - chevW,
                    it->y + ((it->h - ag_fontheight(0)) / 2), (char *) ">",
                    it->danger ? tcol : acfg_var.textfg_gray, 0);
            if (it->divider) {
              ag_rect(&content_cv, it->x + (agdp() * 4), it->y + it->h - 1, it->w - (agdp() * 8), 1,
                      ag_calculatealpha(acfg_var.controlbg, acfg_var.border, 120));
            }
          }
        }

        /* Composite backdrop + scrolled viewport + slim scrollbar indicator */
        ag_draw(&frame, &backdrop, 0, 0);
        ag_draw_ex(&frame, &content_cv, vpX, vpY, 0, saved_scroll, vpW, vpH);
        if (maxScroll > 0) {
          int sbW = max(agdp() / 2, 3);
          int sbX = winX + winW - (agdp() * 2);
          int thH = max((vpH * vpH) / max(contentH, 1), agdp() * 8);
          int thY = vpY + ((saved_scroll * (vpH - thH)) / maxScroll);
          ag_roundgrad(&frame, sbX, thY, sbW, thH, acfg_var.selectbg, acfg_var.selectbg, sbW / 2);
        }
        ag_draw(NULL, &frame, 0, 0);
        ag_sync();
        dirty = 0;
      }

      ATEV atev;
      int act = atouch_wait(&atev);
      switch (act) {
        case ATEV_BACK:
          if (!atev.d) {
            ani_audio_play("back");
            picked_action = ASET_ACT_CLOSE;
          }
          break;

        case ATEV_MOUSEDN: {
          dragging = 0;
          pressed_idx = -1;
          drag_start_y = atev.y;
          drag_start_scroll = saved_scroll;

          /* Outside modal sheet or on Close 'X' pill */
          if (atev.x < winX || atev.x > winX + winW || atev.y < winY || atev.y > winY + winH) {
            ani_audio_play("back");
            picked_action = ASET_ACT_CLOSE;
            break;
          }
          int tol = agdp() * 3;
          if (atev.x >= clsX - tol && atev.x <= clsX + clsSz + tol &&
              atev.y >= clsY - tol && atev.y <= clsY + clsSz + tol) {
            vibrate(14);
            ani_audio_play("back");
            picked_action = ASET_ACT_CLOSE;
            break;
          }
          if (atev.x >= vpX && atev.x < vpX + vpW && atev.y >= vpY && atev.y < vpY + vpH) {
            int cx = atev.x - vpX;
            int cy = (atev.y - vpY) + saved_scroll;
            int i;
            for (i = item_cnt - 1; i >= 0; i--) {
              if (items[i].action == ASET_ACT_NONE) continue;
              if (cx >= items[i].x && cx < items[i].x + items[i].w &&
                  cy >= items[i].y && cy < items[i].y + items[i].h) {
                pressed_idx = i;
                vibrate(14);
                dirty = 1;
                break;
              }
            }
          }
        } break;

        case ATEV_MOUSEMV: {
          int dy = atev.y - drag_start_y;
          if (!dragging && maxScroll > 0 && abs(dy) > agdp() * 2) {
            dragging = 1;
            pressed_idx = -1;
          }
          if (dragging) {
            int ns = drag_start_scroll - dy;
            if (ns < 0) ns = 0;
            if (ns > maxScroll) ns = maxScroll;
            if (ns != saved_scroll) {
              saved_scroll = ns;
              dirty = 1;
            }
          }
        } break;

        case ATEV_MOUSEUP: {
          if (!dragging && pressed_idx >= 0 && pressed_idx < item_cnt) {
            picked_action = items[pressed_idx].action;
            ani_audio_play("tap");
          }
          pressed_idx = -1;
          dragging = 0;
          if (picked_action == ASET_ACT_NONE) dirty = 1;
        } break;
      }
    }

    ag_ccanvas(&frame);
    ag_ccanvas(&content_cv);
    ag_ccanvas(&backdrop);
    on_dialog_window = 0;
    aw_unmuteparent(parent, tmpc);

    switch (picked_action) {
      case ASET_ACT_CLOSE:
        keep_hub = 0;
        break;
      case ASET_ACT_THEME:
        if (aw_theme_dialog(parent)) any_changed = 1;
        break;
      case ASET_ACT_ACCENT:
        if (aw_accent_dialog(parent)) any_changed = 1;
        break;
      case ASET_ACT_ICONPACK:
        if (aw_icon_pack_dialog(parent)) any_changed = 1;
        break;
      case ASET_ACT_FONT:
        if (aw_font_dialog(parent)) any_changed = 1;
        break;
      case ASET_ACT_UISCALE:
        if (aw_ui_scale_dialog(parent)) {
          any_changed = 1;
          aw_reopen_appearance = 1;
          keep_hub = 0;
        }
        break;
      case ASET_ACT_FONTSIZE:
        if (aw_font_scale_dialog(parent)) {
          any_changed = 1;
          aw_reopen_appearance = 1;
          keep_hub = 0;
        }
        break;
      case ASET_ACT_TRANS:
        aw_transition_dialog(parent);
        break;
      case ASET_ACT_BRIGHTNESS:
        aw_brightness_dialog(parent);
        break;
      case ASET_ACT_SOUND:
        aw_sound_pack_dialog(parent);
        break;
      case ASET_ACT_HAPTICS: {
        byte next = ani_settings_get_haptics() ? 0 : 1;
        ani_settings_set_haptics(next);
        if (next) vibrate(15);
      } break;
      case ASET_ACT_ROTATE:
        ani_settings_cycle_touch_rot();
        vibrate(15);
        any_changed = 1;
        aw_reopen_appearance = 1;
        keep_hub = 0;
        break;
      case ASET_ACT_LANG:
        if (aw_language_dialog(parent)) any_changed = 1;
        break;
      case ASET_ACT_ANF:
        afm_run(parent, NULL);
        return 3;
      case ASET_ACT_PRESETS:
        aw_presets_submenu(parent);
        return 3;
      case ASET_ACT_ABOUT:
        aw_about_dialog(parent);
        break;
      case ASET_ACT_QUIT:
        if (aw_confirm(parent, AROMA_NAME " " AROMA_VERSION, acfg_var.text_quit_msg, "@alert", NULL, NULL)) {
          return 2;
        }
        break;
    }
  }

  return any_changed ? 3 : 0;
}

byte aw_themes_submenu(AWINDOWP parent) {
  return aw_android_settings_hub(parent);
}

byte aw_showmenu(AWINDOWP parent) {
  return aw_android_settings_hub(parent);
}