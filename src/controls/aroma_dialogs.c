/*
 * AROMA-Next UI: Standard Modal Dialogs & Touch Calibration
 */
#include "aroma_controls_internal.h"

int aw_modal_width(int pad, int max_dp) {
  int w = agw() - (pad * 2);
  int ref_dp = ag_get_base_dp();
  if (agdp() > ref_dp) ref_dp = agdp();
  int cap = ref_dp * max_dp;
  if (cap > 0 && w > cap) {
    w = cap;
  }
  return w;
}

/* Tighten vertical sheet metrics proportionally if high DPI or Landscape exceeds screen height */
void aw_clamp_sheet_layout(int item_cnt, int * topPad, int * pad, int * vpad, int * btnH, int * winH) {
  if (*winH <= agh() - (agdp() * 6) || item_cnt <= 0) {
    return;
  }
  *topPad = agdp() * 4;
  *pad    = agdp() * 2;
  *vpad   = max(1, agdp() * 2);
  int avail = agh() - *topPad - *pad - (*vpad * item_cnt) - (agdp() * 6);
  *btnH   = max(avail / item_cnt, ag_fontheight(0) + (agdp() * 3));
  *winH   = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
  if (*winH > agh() - (agdp() * 2)) {
    *vpad = max(2, *vpad / 2);
    avail = agh() - *topPad - *pad - (*vpad * item_cnt) - (agdp() * 2);
    *btnH = max(avail / item_cnt, ag_fontheight(0) + (agdp() * 2));
    *winH = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
  }
  if (*winH > agh()) {
    *topPad = max(agdp() * 2, 4);
    *pad    = max(agdp(), 2);
    *vpad   = max(2, agdp() / 2);
    avail   = agh() - *topPad - *pad - (*vpad * item_cnt);
    *btnH   = max(avail / item_cnt, ag_fontheight(0) + 4);
    *winH   = *topPad + ((*btnH + *vpad) * item_cnt) + *pad;
    if (*winH > agh()) *winH = agh();
  }
}

void aw_draw_dialog_border(CANVAS * c, PNGCANVASP winp, int winX, int winY, int winW, int winH, int titH) {
  (void) winp;
  if (aui_is_m3()) {
    return;
  }
  int dlg_id = atheme_id("img.dialog");
  if (dlg_id >= 0 && acfg_var.theme_9p[dlg_id]) {
    return;
  }
  if (acfg_var.border == acfg_var.dialogbg) {
    return;
  }
  int bw = agdp() / 3;
  if (bw < 2) bw = 2;
  int bh = (bw > 2) ? 2 : bw;
  ag_rect(c, winX, winY, winW, bw, acfg_var.border);
  ag_rect(c, winX, winY + winH - bw, winW, bw, acfg_var.border);
  ag_rect(c, winX, winY, bw, winH, acfg_var.border);
  ag_rect(c, winX + winW - bw, winY, bw, winH, acfg_var.border);
  if (titH > bw) {
    ag_rect(c, winX, winY + titH - bh, winW, bh, acfg_var.border);
  }
}

void aw_textdialog(AWINDOWP parent, char * titlev, char * text, char * ok_text) {
  // actext(hWin,txtX,txtY,txtW,txtH,text,0);
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[64];
  snprintf(title, 64, "%s", titlev);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = pad;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  int txtH    = agh() / 2;
  int infH    = txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 2) + vpadB;
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? txtW : (winW / 2);
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? txtX : (winX + ((winW - btnW) / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  AWINDOWP hWin   = aw(&alertbg);
  actext(hWin, txtX, txtY, txtW, txtH, text, 0);
  ACONTROLP okbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (ok_text == NULL ? acfg_var.text_ok : ok_text), 0, 5);
  // aw_show_ex(hWin, 5, 0, okbtn);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, okbtn);
  /*
  aw_show(hWin);
  aw_setfocus(hWin, okbtn);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
}
void aw_alert(AWINDOWP parent, char * titlev, char * textv, char * img, char * ok_text) {
  if (img) {
    if (strstr(img, "alert") != NULL) ani_audio_play("warn");
    else if (strstr(img, "confirm") != NULL) ani_audio_play("ok");
  }
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[96];
  char text[2048];
  snprintf(title, sizeof(title), "%s", titlev);
  snprintf(text, sizeof(text), "%s", textv);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = -1;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  
  if (apng_load(&ap, img)) {
    imgE      = 1;
    imgW      = aui_is_m3() ? (agdp() * 22) : min(ap.w, agdp() * 30);
    imgH      = aui_is_m3() ? (agdp() * 22) : min(ap.h, agdp() * 30);
    int imgA  = pad + imgW;
    txtX     += imgA;
    txtW     -= imgA;
  }
  
  int txtH    = ag_txtheight(txtW, text, 0);
  int infH    = ((imgE) && (txtH < imgH)) ? imgH : txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 3);
  
  if (vpadB != -1) {
    winH    = titH + infH + btnH + (pad * 2) + vpadB;
  }
  
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY + ((infH - txtH) / 2);
  int imgY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? (winW - (pad * 2)) : (winW / 2);
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? (winX + pad) : (winX + ((winW - btnW) / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX, winY, winW, winH)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX, winY, winW, winH, titH);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  
  //-- Draw Image
  if (imgE) {
    apng_stretch(&alertbg, &ap, vimgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  if (!aui_is_m3()) {
    ag_textf(&alertbg, txtW, txtX + 1, txtY + 1, text, acfg_var.dialogbg, 0);
  }
  ag_text(&alertbg, txtW, txtX, txtY, text, acfg_var.dialogfg, 0);
  AWINDOWP hWin   = aw(&alertbg);
  ACONTROLP okbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (ok_text == NULL ? acfg_var.text_ok : ok_text), 0, 5);
  // aw_show_ex(hWin, 5, 0, NULL);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, aui_is_m3() ? okbtn : NULL);
  /*
  aw_show(hWin);
  */
  byte ondispatch = 1;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
}
byte aw_confirm(AWINDOWP parent, char * titlev, char * textv, char * img, char * yes_text, char * no_text) {
  CANVAS * tmpc = aw_muteparent(parent);
  //-- Set Mask
  on_dialog_window = 1;
  CANVAS * maskc = aw_maskparent();
  //ag_sync();
  //ag_sync_fade(acfg_var.fadeframes);
  char title[96];
  char text[2048];
  snprintf(title, sizeof(title), "%s", titlev);
  snprintf(text, sizeof(text), "%s", textv);
  int pad   = agdp() * 4;
  int winW  = aw_modal_width(pad, 210);
  int winX  = (agw() - winW) / 2;
  int txtW  = winW - (pad * 2);
  int txtX  = winX + pad;
  int btnH  = agdp() * 20;
  int titW  = ag_txtwidth(title, 1);
  int titH  = ag_fontheight(1) + (pad * 2);
  PNGCANVASP winp = atheme("img.dialog");
  PNGCANVASP titp = atheme("img.dialog.titlebar");
  APNG9      winv;
  APNG9      titv;
  int vtitY = -1;
  int vpadB = -1;
  int vimgX = winX + pad;
  
  if (titp != NULL) {
    if (apng9_calc(titp, &titv, 1)) {
      int tmptitH = titH - (pad * 2);
      titH        = tmptitH + (titv.t + titv.b);
      vtitY       = titv.t;
    }
  }
  
  if (winp != NULL) {
    if (apng9_calc(winp, &winv, 1)) {
      txtW = winW - (winv.l + winv.r);
      txtX = winX + winv.l;
      vimgX = winX + winv.l;
      vpadB = winv.b;
    }
  }
  
  //-- Load Icon
  PNGCANVAS ap;
  byte imgE = 0;
  int imgW = 0;
  int imgH = 0;
  
  if (apng_load(&ap, img)) {
    imgE      = 1;
    imgW      = aui_is_m3() ? (agdp() * 22) : min(ap.w, agdp() * 30);
    imgH      = aui_is_m3() ? (agdp() * 22) : min(ap.h, agdp() * 30);
    int imgA  = pad + imgW;
    txtX     += imgA;
    txtW     -= imgA;
  }
  
  int txtH    = ag_txtheight(txtW, text, 0);
  int infH    = ((imgE) && (txtH < imgH)) ? imgH : txtH;
  //-- Calculate Window Size & Position
  int winH    = titH + infH + btnH + (pad * 3);
  
  if (vpadB != -1) {
    winH    = titH + infH + btnH + (pad * 2) + vpadB;
  }
  
  int winY    = (agh() / 2) - (winH / 2);
  //-- Calculate Title Size & Position
  int titX    = winX + ((winW - titW) / 2);
  int titY    = winY + pad;
  
  if (vtitY != -1) {
    titY = winY + vtitY;
  }
  
  //-- Calculate Text Size & Position
  int infY    = winY + titH + pad;
  int txtY    = infY + ((infH - txtH) / 2);
  int imgY    = infY;
  //-- Calculate Button Size & Position
  int btnW    = aui_is_m3() ? ((winW - (pad * 3)) / 2) : ((txtW / 2) - (pad / 2));
  int btnY    = infY + infH + pad;
  int btnX    = aui_is_m3() ? (winX + pad) : txtX;
  int btnX2   = aui_is_m3() ? (btnX + btnW + pad) : (txtX + (txtW / 2) + (pad / 2));
  //-- Initializing Canvas
  CANVAS alertbg;
  ag_canvas(&alertbg, agw(), agh());
  ag_draw(&alertbg, agc(), 0, 0);
  
  if (aui_is_m3()) {
    int m3r = agdp() * 10;
    ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border, m3r + 1);
    ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg, m3r);
    ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg, m3r, 1, 1, 0, 0);
    ag_rect(&alertbg, winX, winY + titH - 1, winW, 1, acfg_var.border);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  else {
    //-- Draw Window
    if (!atheme_draw("img.dialog", &alertbg, winX - 1, winY - 1, winW + 2, winH + 2)) {
      ag_roundgrad(&alertbg, winX - 1, winY - 1, winW + 2, winH + 2, acfg_var.border, acfg_var.border_g, (acfg_var.roundsz * agdp()) + 1);
      ag_roundgrad(&alertbg, winX, winY, winW, winH, acfg_var.dialogbg, acfg_var.dialogbg_g, acfg_var.roundsz * agdp());
    }
    
    //-- Draw Title
    if (!atheme_draw("img.dialog.titlebar", &alertbg, winX, winY, winW, titH)) {
      ag_roundgrad_ex(&alertbg, winX, winY, winW, titH, acfg_var.dlgtitlebg, acfg_var.dlgtitlebg_g, acfg_var.roundsz * agdp(), 1, 1, 0, 0);
    }
    aw_draw_dialog_border(&alertbg, winp, winX - 1, winY - 1, winW + 2, winH + 2, titH + 1);
    
    ag_textf(&alertbg, titW + (agdp() * 2), titX + 1, titY + 1, title, acfg_var.dlgtitlebg_g, 1);
    ag_text(&alertbg, titW + (agdp() * 2), titX, titY, title, acfg_var.dlgtitlefg, 1);
  }
  
  //-- Draw Image
  if (imgE) {
    apng_stretch(&alertbg, &ap, vimgX, imgY, imgW, imgH, 0, 0, ap.w, ap.h);
    apng_close(&ap);
  }
  
  //-- Draw Text
  if (!aui_is_m3()) {
    ag_textf(&alertbg, txtW, txtX + 1, txtY + 1, text, acfg_var.dialogbg, 0);
  }
  ag_text(&alertbg, txtW, txtX, txtY, text, acfg_var.dialogfg, 0);
  AWINDOWP hWin   = aw(&alertbg);
  ACONTROLP yesbtn = acbutton(hWin, btnX, btnY, btnW, btnH, (yes_text == NULL ? acfg_var.text_yes : yes_text), 0, 6);
  acbutton(hWin, btnX2, btnY, btnW, btnH, (no_text == NULL ? acfg_var.text_no : no_text), 0, 5);
  //aw_show_ex(hWin, 5, 0, NULL);
  aw_show_ex2(hWin, 5, winX - 1, winY - 1, winW + 2, winH + 2, aui_is_m3() ? yesbtn : NULL);
  byte ondispatch = 1;
  byte res = 0;
  
  while (ondispatch) {
    dword msg = aw_dispatch(hWin);
    
    switch (aw_gm(msg)) {
      case 6:
        res = 1;
        ondispatch = 0;
        break;
        
      case 5:
        ondispatch = 0;
        break;
    }
  }
  
  aw_destroy(hWin);
  ag_ccanvas(&alertbg);
  on_dialog_window = 0;
  aw_unmaskparent(parent, tmpc, maskc, winX - 1, winY - 1, winW + 2, winH + 2);
  return res;
}
void aw_help_dialog(AWINDOWP parent) {
}

/* Capacitive touchscreens report native coordinates directly; kept as Edify compat stub */
byte aw_calibtools(AWINDOWP parent) {
  (void) parent;
  return 1;
}
