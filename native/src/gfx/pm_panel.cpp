// Tu-154M native GFX: the Plane Maker generic instruments of the xp154 panel (acf PANEL_3D) that X-Plane draws natively
// onto the panel texture: rotary (image, rotation by key frames), pointer (image moved along one axis), LED (digits of
// the -4 glyph atlas), text (string dataref, glyph atlas). Port of avi/pm_panel/pm_panel.lua; data pm_data.gen.h.
// Drawn after Panel.png, before the SASL screens (order 0). Clicks: pm_click (old xtlua iPad area, panel px y up).
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstring>
#include <string>
#include "screens.h"
#include "pm_data.gen.h"

namespace t154 {
namespace pmp {
using namespace pm;

static g::Ref gRef[kRefN > 0 ? kRefN : 1];
static int gImg[kImgN > 0 ? kImgN : 1];
static double gMemo[kRefN > 0 ? kRefN : 1];
static int gStamp[kRefN > 0 ? kRefN : 1], gNow = 1;

static double val(int r) {
  if (r < 0) return 0;
  if (gStamp[r] != gNow) { gStamp[r] = gNow; gMemo[r] = gRef[r].ds >= 0 ? 0 : gRef[r].v(); }
  return gMemo[r];
}
static bool shown(const Ent &e) {
  for (int k = 0; k < e.cn; k++) {
    const Cond &c = kCond[e.c0 + k];
    double x = val(c.ref);
    if (c.op == 0) { if (std::fabs(x - c.v) > 1e-4) return false; }
    else if (c.op == 1) { if (x < c.v - 1e-4) return false; }   // X-Plane SHOW_GREATER / LESS are inclusive
    else if (x > c.v + 1e-4) return false;
  }
  return true;
}
static double kfmap(const Ent &e, double x) {
  if (e.kn == 0) return x;
  const Kf *kf = &kKf[e.k0];
  if (e.kn == 1 || x <= kf[0].in) return kf[0].out;
  for (int k = 1; k < e.kn; k++) {
    const Kf &a = kf[k - 1], &b = kf[k];
    if (x <= b.in) {
      if (b.in == a.in) return b.out;
      return a.out + (b.out - a.out) * (x - a.in) / (b.in - a.in);
    }
  }
  return kf[e.kn - 1].out;
}

// glyph atlases (X-Plane -4 images, measured by AVI on TYPE/dig_text-4.png and TYPE/green-4.png):
// text = one row, pitch 24.6 px of 1300: cell 0 blank, 1..10 '0'-'9', 11..36 'A'-'Z', 38 '_', 40 '-', 50 '/'
// LED = 6 rows of 49 px (row 0 = top used), digits '0'-'9' at pitch 32.4 px of 512
static void draw_text(const Ent &e, const char *s) {
  int img = gImg[e.img], tw, th;
  if (!g::tex_size(img, tw, th)) return;
  static const char *MAP = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  float pitch = 24.6f * tw / 1300.f, gh = e.h, gw = pitch * gh / th, x = e.x0;
  for (const char *p = s; *p; p++) {
    char ch = (char)toupper((unsigned char)*p);
    int cell = 0;
    if (ch == '_') cell = 38; else if (ch == '-') cell = 40; else if (ch == '/') cell = 50;
    else { const char *f = strchr(MAP, ch); cell = f && ch ? (int)(f - MAP) : 0; }
    if (cell > 0) g::tex_part(img, x, e.y, gw, gh, cell * pitch, 0, pitch, (float)th);
    x += gw;
  }
}
static void draw_led(const Ent &e, double v) {
  int img = gImg[e.img], tw, th;
  if (!g::tex_size(img, tw, th)) return;
  int n = e.dig ? e.dig : 1;
  char fmt[16], s[64], d[64];
  snprintf(fmt, sizeof fmt, "%%0%d.%df", n, e.dec);
  snprintf(s, sizeof s, fmt, v);
  int j = 0;
  for (const char *p = s; *p && j < 63; p++) if (*p != '.') d[j++] = *p;
  d[j] = 0;
  const char *q = j > n ? d + (j - n) : d;
  float cw = 32.4f * tw / 512.f, ch = th / 6.f, w = e.w / n;
  // 06/12 user (MSRP/ITV clock: "the third number is on 4th place and 4th place is not displayed"): a slot wider than the
  // glyph's own aspect (ITV fields, re-measured on the panel's digit windows) gets the glyph at its natural width,
  // centred in the slot, instead of stretched; narrower slots are still squeezed as before.
  const float gw = (w > e.h * cw / ch) ? e.h * cw / ch : w, dx = (w - gw) / 2;
  for (int k = 0; k < n && q[k]; k++) {
    if (q[k] < '0' || q[k] > '9') continue;
    g::tex_part(img, e.x + k * w + dx, e.y, gw, e.h, (q[k] - '0') * cw, th - ch, cw, ch);
  }
}

static void init() {
  for (int i = 0; i < kRefN; i++) gRef[i].bind(kRef[i]);
  std::string b;
  for (int i = 0; i < kImgN; i++) { b = std::string("cockpit_3d/generic/") + kImg[i]; gImg[i] = g::image(b.c_str(), g::XP); }
}
static void draw() {
  gNow++;
  for (int k = 0; k < kEntN; k++) {
    const Ent &e = kEnt[k];
    if (e.img < 0 || !shown(e)) continue;
    switch (e.t) {
      case 0: {   // rotary
        double ang = (e.rt == 3 && e.dref >= 0) ? kfmap(e, val(e.dref)) : 0;
        if (ang != 0) g::tex_rot(gImg[e.img], (float)-ang, e.x, e.y, e.w, e.h); else g::tex(gImg[e.img], e.x, e.y, e.w, e.h);
        break;
      }
      case 1: {   // pointer
        double d = e.dref >= 0 ? kfmap(e, val(e.dref)) : 0;
        if (e.vert) g::tex(gImg[e.img], e.x, (float)(e.y + d), e.w, e.h); else g::tex(gImg[e.img], (float)(e.x + d), e.y, e.w, e.h);
        break;
      }
      case 2: draw_led(e, e.dref >= 0 ? val(e.dref) : 0); break;
      case 3: {
        if (e.dref < 0) break;
        const g::Ref &r = gRef[e.dref];
        if (r.ds >= 0) {
          // 03/12 user: TCAS2000 / ATC control head "STBY" overflowed the display. The two text lines (y 311 / 274, h 36.3)
          // stick out of the 64 px display window (tcasbg y 279.7..344): line 2 by 5.7 px at the bottom, line 1 by 3.3 px at
          // the top, and the 3D display face only shows the window. Fit both lines inside it.
          if (e.img >= 0 && e.y > 270 && e.y < 315 && e.x0 > 1150 && e.x0 < 1160) {
            Ent f = e;
            f.h = 29.f;
            f.y = e.y > 300 ? 315.f : 285.f;   // user screenshot: the 3D face cuts line 2 ~10 px above the window edge
            f.x0 = e.x0 + 4;
            draw_text(f, r.s());
          } else draw_text(e, r.s());
        }
        else { char b[32]; snprintf(b, sizeof b, "%g", r.v()); draw_text(e, b); }
        break;
      }
      default: break;
    }
  }
}

// clicks (panel px, y up): topmost visible clickable instrument whose click box contains the point
static const Ent *gHeld = nullptr;
bool pm_click(float x, float y, bool down) {
  gNow++;
  if (!down) {
    if (gHeld && gHeld->rt == 2 && gHeld->dref >= 0) gRef[gHeld->dref].set(0);
    gHeld = nullptr;
    return true;
  }
  const Ent *h = nullptr;
  for (int k = kEntN - 1; k >= 0; k--) {
    const Ent &e = kEnt[k];
    if (e.hasClick && x >= e.click[0] && x <= e.click[2] && y >= e.click[1] && y <= e.click[3] && shown(e)) { h = &e; break; }
  }
  if (!h) return false;
  gHeld = h;
  if (h->t == 4 && h->cmd >= 0) { run_command_name(kCmd[h->cmd], BEGIN); run_command_name(kCmd[h->cmd], END); }
  else if (h->dref >= 0 && (h->rt == 1 || h->rt == 2 || h->rt == 3)) {
    double v = h->kn ? kKf[h->k0 + h->kn - 1].in : 1;
    if (h->rt == 3) v = val(h->dref) + 1;
    gRef[h->dref].set(v);
  }
  return true;
}

T154_SCREEN(pm_panel, scr::PANEL, 0, init, draw)

}  // namespace pmp
}  // namespace t154
