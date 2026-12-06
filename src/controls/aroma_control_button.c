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
 * AROMA-Next UI: Zero-Canvas Procedural Material 3 Button Control
 * Draws directly onto the parent window canvas without allocating 3 full
 * 32-bit snapshot buffers per button (~25-30 MB RAM saved on QHD+ panels).
 */
#include "../aroma.h"

/***************************[ BUTTON ]**************************/
typedef struct {
  char * text;
  byte   isbig;
  byte   touchmsg;
  byte   focused;
  byte   pushed;
} ACBUTTOND, * ACBUTTONDP;

dword acbutton_oninput(void * x, int action, ATEV * atev) {
  ACONTROLP ctl  = (ACONTROLP) x;
  if (ctl->h <= 0 || ctl->w <= 0) return 0;
  ACBUTTONDP  d  = (ACBUTTONDP) ctl->d;
  dword msg = 0;

  switch (action) {
    case ATEV_MOUSEDN: {
        vibrate(30);
        d->pushed = 1;
        msg = aw_msg(0, 1, 0, 0);
        ctl->ondraw(ctl);
      }
      break;

    case ATEV_MOUSEUP: {
        d->pushed = 0;

        if (aw_touchoncontrol(ctl, atev->x, atev->y)) {
          ani_audio_play((d->touchmsg == 5) ? "back" : "tap");
          msg = aw_msg(d->touchmsg, 1, 0, 0);
        }
        else {
          msg = aw_msg(0, 1, 0, 0);
        }

        ctl->ondraw(ctl);
      }
      break;

    case ATEV_SELECT: {
        if (atev->d) {
          vibrate(30);
          d->pushed = 1;
          msg = aw_msg(0, 1, 0, 0);
          ctl->ondraw(ctl);
        }
        else {
          d->pushed = 0;
          msg = aw_msg(d->touchmsg, 1, 0, 0);
          ctl->ondraw(ctl);
        }
      }
      break;
  }

  return msg;
}

void acbutton_ondraw(void * x) {
  ACONTROLP  ctl = (ACONTROLP) x;
  if (ctl->h <= 0 || ctl->w <= 0) return;
  ACBUTTONDP d   = (ACBUTTONDP) ctl->d;
  CANVAS *   pc  = &ctl->win->c;

  int bx = ctl->x;
  int by = ctl->y;
  int bw = ctl->w;
  int bh = ctl->h;
  int pill_r = (acfg()->btnroundsz <= 2)
                 ? max(acfg()->btnroundsz * agdp() / 2, 1)
                 : min(bh / 2, agdp() * 12);

  /* Restore crisp window background behind rounded pill corners */
  if (ctl->win->bg != NULL) {
    ag_draw_ex(pc, ctl->win->bg, bx, by, bx, by, bw, bh);
  }

  color fg = acfg()->controlfg;
  if (d->pushed) {
    ag_roundgrad(pc, bx, by, bw, bh, acfg()->selectbg, acfg()->selectbg, pill_r);
    fg = acfg()->selectfg;
  }
  else if (d->focused) {
    color m3_focus_bg = ag_calculatealpha(acfg()->controlbg, acfg()->selectbg, 45);
    ag_roundgrad(pc, bx, by, bw, bh, acfg()->selectbg, acfg()->selectbg, pill_r);
    ag_roundgrad(pc, bx + 2, by + 2, bw - 4, bh - 4, m3_focus_bg, m3_focus_bg, max(pill_r - 2, 1));
    fg = acfg()->controlfg;
  }
  else {
    ag_roundgrad(pc, bx, by, bw, bh, acfg()->border, acfg()->border, pill_r);
    ag_roundgrad(pc, bx + 1, by + 1, bw - 2, bh - 2, acfg()->controlbg, acfg()->controlbg, max(pill_r - 1, 1));
    fg = acfg()->controlfg;
  }

  if (d->text != NULL && d->text[0] != '\0') {
    int txtw     = ag_txtwidth(d->text, d->isbig);
    int txth     = ag_fontheight(d->isbig);
    int txtx     = bx + ((bw - txtw) / 2);
    int txty     = by + ((bh - txth) / 2);
    int txtDrawW = min(bw - (agdp() * 2), txtw + (agdp() * 2));
    if (txtDrawW < txtw) {
      txtDrawW = txtw;
    }
    if (txtx < bx + agdp()) {
      txtx = bx + agdp();
    }
    ag_text(pc, txtDrawW, txtx, txty, d->text, fg, d->isbig);
  }
}

void acbutton_ondestroy(void * x) {
  ACONTROLP  ctl = (ACONTROLP) x;
  ACBUTTONDP d   = (ACBUTTONDP) ctl->d;
  if (d != NULL) {
    if (d->text != NULL) {
      free(d->text);
      d->text = NULL;
    }
    free(d);
    ctl->d = NULL;
  }
}

void acbutton_settext(ACONTROLP ctl, const char * text) {
  if (!ctl || !ctl->d) return;
  ACBUTTONDP d = (ACBUTTONDP) ctl->d;
  if (d->text != NULL) {
    free(d->text);
  }
  d->text = strdup(text ? text : "");
  ctl->ondraw(ctl);
}

byte acbutton_onfocus(void * x) {
  ACONTROLP  ctl = (ACONTROLP) x;
  ACBUTTONDP d   = (ACBUTTONDP) ctl->d;
  d->focused = 1;
  ctl->ondraw(ctl);
  return 1;
}

void acbutton_onblur(void * x) {
  ACONTROLP  ctl = (ACONTROLP) x;
  ACBUTTONDP d   = (ACBUTTONDP) ctl->d;
  d->focused = 0;
  ctl->ondraw(ctl);
}

ACONTROLP acbutton(
  AWINDOWP win,
  int x,
  int y,
  int w,
  int h,
  char * text,
  byte isbig,
  byte touchmsg
) {
  //-- Validate Minimum Size (respect compact sheet slots so buttons never overlap neighbors)
  int minH = ag_fontheight(isbig) + (agdp() * 4);
  if (minH < agdp() * 8) {
    minH = agdp() * 8;
  }
  if (h < minH) {
    h = minH;
  }

  if (w < agdp() * 16) {
    w = agdp() * 16;
  }

  //-- Initializing Button Data
  ACBUTTONDP d = (ACBUTTONDP) malloc(sizeof(ACBUTTOND));
  memset(d, 0, sizeof(ACBUTTOND));
  d->text     = strdup((text != NULL) ? text : "");
  d->isbig    = isbig;
  d->touchmsg = touchmsg;
  d->focused  = 0;
  d->pushed   = 0;

  //-- Initializing Control
  ACONTROLP ctl  = malloc(sizeof(ACONTROL));
  ctl->ondestroy = &acbutton_ondestroy;
  ctl->oninput   = &acbutton_oninput;
  ctl->ondraw    = &acbutton_ondraw;
  ctl->onblur    = &acbutton_onblur;
  ctl->onfocus   = &acbutton_onfocus;
  ctl->win       = win;
  ctl->x         = x;
  ctl->y         = y;
  ctl->w         = w;
  ctl->h         = h;
  ctl->forceNS   = 0;
  ctl->d         = (void *) d;
  aw_add(win, ctl);
  return ctl;
}
