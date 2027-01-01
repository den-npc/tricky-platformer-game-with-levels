// Runs the web game's own JavaScript on a handheld: QuickJS for the code, NanoVG (OpenGL ES 2) for the
// canvas, a small synthesizer in place of WebAudio, evdev for the buttons.
#include <SDL.h>
#include <SDL_opengles2.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "quickjs.h"
#include "gl_load.h"
#include "nanovg.h"
#define NANOVG_GLES2_IMPLEMENTATION
#include "nanovg_gl.h"

static JSContext *js;
static NVGcontext *vg;
static int W = 640, H = 480, quit;

// ------------------------------------------------------------------ sound
#define RATE 44100
#define VOICES 160
typedef struct {
  int on, type, np, nf, lp, noise, music, wet, vib;
  double t0; int pos, len;
  float dur, pt[12], pf[12], vr, vd, vol, a, hold, ph, vp, f0[3], f1[3], q[3], det;
  float b0[3], b1[3], b2[3], a1[3], a2[3], x1[3], x2[3], y1[3], y2[3];
  float freq, env;
} Voice;
static Voice vo[VOICES];
static SDL_AudioDeviceID dev;
static double played;            // samples
static float master = .5f, busv = 1, bust = 1, bustc = .15f, bust2 = -1, bustc2 = .5f;
static double bus2at;
static float echo[RATE]; static int ei;
static float comp;               // compressor envelope
static unsigned rs = 2463534242u;
static inline float noise(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (int)rs * 4.6566129e-10f; }

static void coeffs(Voice *v, float u) {
  for (int i = 0; i < v->nf; i++) {
    float f = v->noise ? v->f0[i] * powf(v->f1[i] / v->f0[i], u) : v->f0[i] + (v->f1[i] - v->f0[i]) * u;
    if (f > RATE * .45f) f = RATE * .45f;
    float w = 6.2831853f * f / RATE, s = sinf(w), c = cosf(w);
    float al = v->lp ? s / (2 * powf(10, v->q[i] / 20)) : s / (2 * v->q[i]), n = 1 / (1 + al);
    if (v->lp) { v->b0[i] = (1 - c) / 2 * n; v->b1[i] = (1 - c) * n; v->b2[i] = v->b0[i]; }
    else { v->b0[i] = al * n; v->b1[i] = 0; v->b2[i] = -al * n; }
    v->a1[i] = -2 * c * n; v->a2[i] = (1 - al) * n;
  }
}
static inline float blep(float t, float d) {
  if (t < d) { t /= d; return t + t - t * t - 1; }
  if (t > 1 - d) { t = (t - 1) / d; return t * t + t + t + 1; }
  return 0;
}
static void render(Voice *v, float *dry, float *bus, float *wet, int n) {
  int i = 0;
  double st = v->t0 - played;
  if (v->pos == 0) { if (st >= n) return; if (st > 0) i = (int)st; }
  while (i < n && v->pos < v->len) {
    float t = v->pos / (float)RATE, u = t / v->dur; if (u > 1) u = 1;
    coeffs(v, u);
    float f = 0, g1, g0;
    if (!v->noise) {
      int k = 1; while (k < v->np && u > v->pt[k]) k++;
      if (k >= v->np) f = v->pf[v->np - 1];
      else { float s = v->pt[k] - v->pt[k - 1]; f = s > 0 ? v->pf[k - 1] * powf(v->pf[k] / v->pf[k - 1], (u - v->pt[k - 1]) / s) : v->pf[k]; }
      f *= v->det;
      float h = v->hold * v->dur;
      g1 = t < v->a ? v->vol * t / v->a : t < h ? v->vol : v->vol * powf(.0001f / v->vol, (t - h) / (v->dur - h > .001f ? v->dur - h : .001f));
      if (g1 < .0001f) g1 = .0001f;
    } else g1 = v->vol;
    g0 = v->env; if (v->pos == 0) g0 = v->noise ? g1 : 0;
    int m = 32; if (m > n - i) m = n - i; if (m > v->len - v->pos) m = v->len - v->pos;
    float gd = (g1 - g0) / m;
    for (int j = 0; j < m; j++, i++) {
      float s;
      if (v->noise) s = noise() * (1 - (v->pos + j) / (float)v->len);
      else {
        float fr = f;
        if (v->vib) { v->vp += v->vr / RATE; if (v->vp > 1) v->vp -= 1; fr += v->vd * sinf(6.2831853f * v->vp); }
        float d = fabsf(fr) / RATE; v->ph += d; if (v->ph >= 1) v->ph -= (int)v->ph;
        float p = v->ph; if (d < 1e-6f) d = 1e-6f;
        switch (v->type) {
          case 0: s = sinf(6.2831853f * p); break;
          case 1: s = p < .5f ? 1 : -1; { float q = p + .5f; if (q >= 1) q -= 1; s += blep(p, d) - blep(q, d); } break;
          case 2: { float q = p + .5f; if (q >= 1) q -= 1; s = 2 * q - 1 - blep(q, d); } break;
          default: s = p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4;
        }
      }
      if (v->nf) {
        float o = 0;
        for (int k = 0; k < v->nf; k++) {
          float y = v->b0[k] * s + v->b1[k] * v->x1[k] + v->b2[k] * v->x2[k] - v->a1[k] * v->y1[k] - v->a2[k] * v->y2[k];
          v->x2[k] = v->x1[k]; v->x1[k] = s; v->y2[k] = v->y1[k]; v->y1[k] = y; o += y;
        }
        s = v->lp || v->noise ? o : o * 2.4f;
      }
      g0 += gd; s *= g0;
      if (v->music) { bus[i] += s; if (v->wet) wet[i] += s; } else dry[i] += s;
    }
    v->env = g1; v->pos += m;
  }
  if (v->pos >= v->len) v->on = 0;
}
static void mix(void *u, Uint8 *out, int bytes) {
  static float dry[4096], bus[4096], wet[4096];
  int n = bytes / 4; Sint16 *o = (Sint16 *)out;
  while (n > 0) {
    int m = n > 1024 ? 1024 : n;
    memset(dry, 0, m * 4); memset(bus, 0, m * 4); memset(wet, 0, m * 4);
    for (int i = 0; i < VOICES; i++) if (vo[i].on) render(&vo[i], dry, bus, wet, m);
    if (bust2 >= 0 && played >= bus2at) { bust = bust2; bustc = bustc2; bust2 = -1; }
    float k = 1 - expf(-1.f / (RATE * bustc));
    for (int i = 0; i < m; i++) {
      int r = ei - (int)(.42f * RATE); if (r < 0) r += RATE;
      float e = echo[r]; echo[ei] = wet[i] + e * .38f; if (++ei == RATE) ei = 0;
      busv += (bust - busv) * k;
      float s = (dry[i] + (bus[i] + e * .45f) * busv) * master, a = fabsf(s);
      comp += (a - comp) * (a > comp ? .0075f : .00009f);
      float db = comp > 1e-5f ? 8.6859f * logf(comp) : -100, g = 5.3f;
      if (db > -24) { float x = db > 6 ? 6 : db; g -= .9167f * (x + 24) * (x + 24) / 60 + (db > 6 ? .9167f * (db - 6) : 0); }
      s *= powf(10, g / 20); s = s > 1 ? 1 : s < -1 ? -1 : s;
      *o++ = s * 32000; *o++ = s * 32000;
    }
    played += m; n -= m;
  }
}
static double num(JSValueConst v) { double d = 0; JS_ToFloat64(js, &d, v); return d; }
static double at(JSValueConst a, int i) { JSValue v = JS_GetPropertyUint32(js, a, i); double d = num(v); JS_FreeValue(js, v); return d; }
static int alen(JSValueConst a) { JSValue v = JS_GetPropertyStr(js, a, "length"); int n = JS_IsUndefined(v) ? 0 : num(v); JS_FreeValue(js, v); return n; }
#define FN(n) static JSValue n(JSContext *c, JSValueConst self, int argc, JSValueConst *v)
#define OK return JS_UNDEFINED
static void add(Voice *v) {
  for (int k = 0; k < v->np; k++) if (v->pf[k] < 20) v->pf[k] = 20;
  v->on = 1; v->len = v->dur * RATE; if (v->len < 1) return;
  SDL_LockAudioDevice(dev);
  for (int i = 0; i < VOICES; i++) if (!vo[i].on) { vo[i] = *v; break; }
  SDL_UnlockAudioDevice(dev);
}
// tone(type, flatPoints, dur, vol, time, attack, hold, vibRate, vibDepth, filterKind 0|1 lp|2 bp, flatFilters)
FN(j_tone) {
  Voice t = {0}; t.type = num(v[0]); int n = alen(v[1]) / 2; if (n > 12) n = 12; t.np = n;
  for (int i = 0; i < n; i++) { t.pt[i] = at(v[1], i * 2); t.pf[i] = at(v[1], i * 2 + 1); }
  t.dur = num(v[2]); t.vol = num(v[3]); t.t0 = num(v[4]) * RATE; t.a = num(v[5]); t.hold = num(v[6]); t.vr = num(v[7]); t.vd = num(v[8]); t.vib = t.vr > 0; t.det = 1;
  int k = num(v[9]); if (k) { t.lp = k == 1; n = alen(v[10]) / 3; if (n > 3) n = 3; t.nf = n; for (int i = 0; i < n; i++) { t.f0[i] = at(v[10], i * 3); t.f1[i] = at(v[10], i * 3 + 1); t.q[i] = at(v[10], i * 3 + 2); } }
  add(&t); OK;
}
FN(j_hiss) {
  Voice t = {0}; t.noise = 1; t.dur = num(v[0]); t.vol = num(v[1]); t.nf = 1; t.f0[0] = num(v[2]); t.f1[0] = num(v[3]); t.t0 = num(v[4]) * RATE; t.q[0] = num(v[5]); add(&t); OK;
}
// note(type, hz, time, dur, vol, attack, lowpass, wet)
FN(j_note) {
  Voice t = {0}; t.type = num(v[0]); t.np = 1; t.pf[0] = num(v[1]); t.det = 1; t.t0 = num(v[2]) * RATE; t.dur = num(v[3]); t.vol = num(v[4]); t.a = num(v[5]); t.hold = t.a / t.dur;
  t.nf = 1; t.lp = 1; t.f0[0] = t.f1[0] = num(v[6]); t.q[0] = 1; t.music = 1; t.wet = num(v[7]); add(&t); OK;
}
FN(j_level) { // target, seconds from now, time constant
  SDL_LockAudioDevice(dev); double a = num(v[1]);
  if (a <= 0) { bust = num(v[0]); bustc = num(v[2]); bust2 = -1; } else { bust2 = num(v[0]); bustc2 = num(v[2]); bus2at = played + a * RATE; }
  SDL_UnlockAudioDevice(dev); OK;
}
FN(j_master) { master = num(v[0]); OK; }
FN(j_time) { return JS_NewFloat64(c, played / RATE); }

// ------------------------------------------------------------------ canvas
typedef struct { NVGcolor fill, stroke; NVGpaint paint; int grad; float alpha, lw, size; int font, align, base; } State;
static State st[64]; static int sp, fonts[2]; static float emk[2];
static int started, kind; static float clipr[4]; // last shape added, for clip()
static int img[32]; static float imw[32], imh[32];
static NVGcolor color(JSValueConst x) {
  const char *s = JS_ToCString(js, x); unsigned v[8] = {0}; int n = 0; NVGcolor r = nvgRGBA(0, 0, 0, 255);
  if (s && *s == '#') {
    for (const char *p = s + 1; *p && n < 8; p++, n++) v[n] = *p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10;
    if (n < 6) r = nvgRGBA(v[0] * 17, v[1] * 17, v[2] * 17, n == 4 ? v[3] * 17 : 255);
    else r = nvgRGBA(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5], n == 8 ? v[6] * 16 + v[7] : 255);
  } else if (s) printf("colour? %s\n", s);
  JS_FreeCString(js, s); return r;
}
#define S st[sp]
#define N(i) (float)num(v[i])
FN(c_save) { nvgSave(vg); if (sp < 63) { st[sp + 1] = st[sp]; sp++; } OK; }
FN(c_restore) { if (sp) { nvgRestore(vg); sp--; } OK; }
FN(c_translate) { nvgTranslate(vg, N(0), N(1)); OK; }
FN(c_rotate) { nvgRotate(vg, N(0)); OK; }
FN(c_scale) { nvgScale(vg, N(0), N(1)); OK; }
FN(c_setTransform) { nvgResetTransform(vg); nvgTransform(vg, N(0), N(1), N(2), N(3), N(4), N(5)); OK; }
FN(c_beginPath) { nvgBeginPath(vg); started = kind = 0; OK; }
FN(c_closePath) { nvgClosePath(vg); OK; }
FN(c_moveTo) { nvgMoveTo(vg, N(0), N(1)); started = 1; OK; }
FN(c_lineTo) { if (started) nvgLineTo(vg, N(0), N(1)); else nvgMoveTo(vg, N(0), N(1)); started = 1; OK; }
FN(c_quad) { nvgQuadTo(vg, N(0), N(1), N(2), N(3)); OK; }
FN(c_rect) { clipr[0] = N(0); clipr[1] = N(1); clipr[2] = N(2); clipr[3] = N(3); kind = 1; nvgRect(vg, clipr[0], clipr[1], clipr[2], clipr[3]); started = 1; OK; }
FN(c_roundRect) {
  float x = N(0), y = N(1), w = N(2), h = N(3), r[4]; started = 1;
  if (JS_IsObject(v[4])) { int n = alen(v[4]); if (n >= 4) for (int i = 0; i < 4; i++) r[i] = at(v[4], i); else for (int i = 0; i < 4; i++) r[i] = at(v[4], 0); }
  else r[0] = r[1] = r[2] = r[3] = N(4);
  if (w < 0) { x += w; w = -w; } if (h < 0) { y += h; h = -h; }
  nvgRoundedRectVarying(vg, x, y, w, h, r[0], r[1], r[2], r[3]); OK;
}
static void ell(float x, float y, float a, float b, float rot, float s, float e, int ccw) {
  nvgSave(vg); nvgTranslate(vg, x, y); if (rot) nvgRotate(vg, rot);
  if (fabsf(e - s) >= 6.283f) nvgEllipse(vg, 0, 0, a, b);
  else if (a == b) nvgArc(vg, 0, 0, a, s, e, ccw ? NVG_CCW : NVG_CW);
  else { nvgScale(vg, a, b); nvgArc(vg, 0, 0, 1, s, e, ccw ? NVG_CCW : NVG_CW); }
  nvgRestore(vg); started = 1;
}
FN(c_arc) { float r = N(2); ell(N(0), N(1), r, r, 0, N(3), N(4), argc > 5 && JS_ToBool(c, v[5])); OK; }
FN(c_ellipse) { clipr[0] = N(0); clipr[1] = N(1); clipr[2] = N(2); clipr[3] = N(3); kind = 2; ell(N(0), N(1), N(2), N(3), N(4), N(5), N(6), argc > 7 && JS_ToBool(c, v[7])); OK; }
static void setfill(void) { nvgGlobalAlpha(vg, S.alpha); if (S.grad) nvgFillPaint(vg, S.paint); else nvgFillColor(vg, S.fill); }
FN(c_fill) { setfill(); nvgFill(vg); OK; }
FN(c_fillRect) { float x = N(0), y = N(1), w = N(2), h = N(3); nvgBeginPath(vg); nvgRect(vg, x, y, w, h); setfill(); nvgFill(vg); OK; }
FN(c_stroke) { nvgGlobalAlpha(vg, S.alpha); nvgStrokeColor(vg, S.stroke); nvgStrokeWidth(vg, S.lw); nvgStroke(vg); OK; }
FN(c_strokeRect) { nvgBeginPath(vg); nvgRect(vg, N(0), N(1), N(2), N(3)); return c_stroke(c, self, 0, v); }
FN(c_clip) { if (kind == 1) nvgIntersectScissor(vg, clipr[0], clipr[1], clipr[2], clipr[3]); else if (kind == 2) nvgEllipseScissor(vg, clipr[0], clipr[1], clipr[2], clipr[3]); OK; }
FN(c_nop) { OK; }
static void setfont(void) { nvgFontFaceId(vg, fonts[S.font]); nvgFontSize(vg, S.size * emk[S.font]); nvgTextAlign(vg, S.align | S.base); }
FN(c_fillText) { const char *t = JS_ToCString(c, v[0]); setfont(); setfill(); nvgText(vg, N(1), N(2), t, NULL); JS_FreeCString(c, t); OK; }
FN(c_measureText) { const char *t = JS_ToCString(c, v[0]); setfont(); nvgSave(vg); nvgResetTransform(vg); float w = nvgTextBounds(vg, 0, 0, t, NULL, NULL); nvgRestore(vg); JS_FreeCString(c, t); JSValue o = JS_NewObject(c); JS_SetPropertyStr(c, o, "width", JS_NewFloat64(c, w)); return o; }
// gradient: radial(x,y,r0,r1,c0,c1) makes the current fill
FN(c_radial) { S.paint = nvgRadialGradient(vg, N(0), N(1), N(2), N(3), color(v[4]), color(v[5])); S.grad = 1; OK; }
FN(c_image) {
  int i = num(v[0]); float x = N(1), y = N(2), w = N(3), h = N(4); if (i < 0 || i > 31 || !img[i]) OK;
  float ih = w * imh[i] / imw[i]; nvgGlobalAlpha(vg, S.alpha); nvgBeginPath(vg); nvgRect(vg, x, y, w, h); nvgFillPaint(vg, nvgImagePattern(vg, x, y, w, ih, 0, img[i], 1)); nvgFill(vg); OK;
}
FN(c_clear) { NVGcolor k = color(v[0]); glClearColor(k.r, k.g, k.b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT); OK; }
enum { P_FILL, P_STROKE, P_LW, P_CAP, P_JOIN, P_ALPHA, P_FONT, P_ALIGN, P_BASE };
static JSValue c_get(JSContext *c, JSValueConst self, int m) { return m == P_ALPHA ? JS_NewFloat64(c, S.alpha) : m == P_LW ? JS_NewFloat64(c, S.lw) : JS_UNDEFINED; }
static JSValue c_set(JSContext *c, JSValueConst self, JSValueConst x, int m) {
  const char *s;
  switch (m) {
    case P_FILL: if (JS_IsString(x)) { S.fill = color(x); S.grad = 0; } OK;
    case P_STROKE: S.stroke = color(x); OK;
    case P_LW: S.lw = num(x); OK;
    case P_ALPHA: S.alpha = num(x); OK;
  }
  s = JS_ToCString(c, x);
  if (m == P_CAP) nvgLineCap(vg, *s == 'r' ? NVG_ROUND : *s == 's' ? NVG_SQUARE : NVG_BUTT);
  else if (m == P_JOIN) nvgLineJoin(vg, *s == 'r' ? NVG_ROUND : *s == 'b' ? NVG_BEVEL : NVG_MITER);
  else if (m == P_FONT) { const char *p = strstr(s, "px"); if (p) { while (p > s && p[-1] != ' ') p--; S.size = atof(p); } S.font = strstr(s, "Nunito") != 0; }
  else if (m == P_ALIGN) S.align = *s == 'c' ? NVG_ALIGN_CENTER : *s == 'r' ? NVG_ALIGN_RIGHT : NVG_ALIGN_LEFT;
  else if (m == P_BASE) S.base = *s == 'm' ? NVG_ALIGN_MIDDLE : *s == 't' ? NVG_ALIGN_TOP : NVG_ALIGN_BASELINE;
  JS_FreeCString(c, s); OK;
}
static const JSCFunctionListEntry canvas[] = {
  JS_CFUNC_DEF("save", 0, c_save), JS_CFUNC_DEF("restore", 0, c_restore), JS_CFUNC_DEF("translate", 2, c_translate), JS_CFUNC_DEF("rotate", 1, c_rotate), JS_CFUNC_DEF("scale", 2, c_scale),
  JS_CFUNC_DEF("setTransform", 6, c_setTransform), JS_CFUNC_DEF("beginPath", 0, c_beginPath), JS_CFUNC_DEF("closePath", 0, c_closePath), JS_CFUNC_DEF("moveTo", 2, c_moveTo), JS_CFUNC_DEF("lineTo", 2, c_lineTo),
  JS_CFUNC_DEF("quadraticCurveTo", 4, c_quad), JS_CFUNC_DEF("rect", 4, c_rect), JS_CFUNC_DEF("roundRect", 5, c_roundRect), JS_CFUNC_DEF("arc", 5, c_arc), JS_CFUNC_DEF("ellipse", 7, c_ellipse),
  JS_CFUNC_DEF("fill", 0, c_fill), JS_CFUNC_DEF("fillRect", 4, c_fillRect), JS_CFUNC_DEF("stroke", 0, c_stroke), JS_CFUNC_DEF("strokeRect", 4, c_strokeRect), JS_CFUNC_DEF("clip", 0, c_clip), JS_CFUNC_DEF("setLineDash", 1, c_nop),
  JS_CFUNC_DEF("fillText", 3, c_fillText), JS_CFUNC_DEF("measureText", 1, c_measureText), JS_CFUNC_DEF("radial", 6, c_radial), JS_CFUNC_DEF("drawImage", 5, c_image), JS_CFUNC_DEF("clear", 1, c_clear),
  JS_CGETSET_MAGIC_DEF("fillStyle", c_get, c_set, P_FILL), JS_CGETSET_MAGIC_DEF("strokeStyle", c_get, c_set, P_STROKE), JS_CGETSET_MAGIC_DEF("lineWidth", c_get, c_set, P_LW), JS_CGETSET_MAGIC_DEF("lineCap", c_get, c_set, P_CAP),
  JS_CGETSET_MAGIC_DEF("lineJoin", c_get, c_set, P_JOIN), JS_CGETSET_MAGIC_DEF("globalAlpha", c_get, c_set, P_ALPHA), JS_CGETSET_MAGIC_DEF("font", c_get, c_set, P_FONT), JS_CGETSET_MAGIC_DEF("textAlign", c_get, c_set, P_ALIGN), JS_CGETSET_MAGIC_DEF("textBaseline", c_get, c_set, P_BASE),
};

// ------------------------------------------------------------------ files and glue
static char *slurp(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL; fseek(f, 0, SEEK_END); long l = ftell(f); rewind(f); char *b = malloc(l + 1); l = fread(b, 1, l, f); b[l] = 0; fclose(f); if (n) *n = l; return b;
}
FN(j_load) { char *s = slurp("save.json", NULL); if (!s) return JS_NULL; JSValue r = JS_NewString(c, s); free(s); return r; }
FN(j_store) { // written beside the old save first, so a flat battery cannot ruin it
  const char *s = JS_ToCString(c, v[0]); FILE *f = fopen("save.tmp", "wb"); if (f) { int ok = fputs(s, f) >= 0; fflush(f); fsync(fileno(f)); if (fclose(f) == 0 && ok) rename("save.tmp", "save.json"); } JS_FreeCString(c, s); OK;
}
FN(j_quit) { quit = 1; OK; }
FN(j_log) { const char *s = JS_ToCString(c, v[0]); printf("%s\n", s); JS_FreeCString(c, s); OK; }
static const JSCFunctionListEntry native[] = {
  JS_CFUNC_DEF("tone", 11, j_tone), JS_CFUNC_DEF("hiss", 6, j_hiss), JS_CFUNC_DEF("note", 8, j_note), JS_CFUNC_DEF("level", 3, j_level), JS_CFUNC_DEF("master", 1, j_master), JS_CFUNC_DEF("time", 0, j_time),
  JS_CFUNC_DEF("load", 0, j_load), JS_CFUNC_DEF("store", 1, j_store), JS_CFUNC_DEF("quit", 0, j_quit), JS_CFUNC_DEF("log", 1, j_log),
};
static int check(JSValue v) {
  if (JS_IsException(v)) { JSValue e = JS_GetException(js), t = JS_GetPropertyStr(js, e, "stack"); const char *m = JS_ToCString(js, e), *k = JS_ToCString(js, t); printf("JS error: %s\n%s\n", m, k ? k : ""); fflush(stdout); JS_FreeCString(js, m); JS_FreeCString(js, k); JS_FreeValue(js, t); JS_FreeValue(js, e); return 1; }
  JS_FreeValue(js, v); return 0;
}

// ------------------------------------------------------------------ buttons, straight from the kernel
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, A = 16, Bb = 32, X = 64, Y = 128, START = 256, SELECT = 512, L1 = 1024, R1 = 2048, L2 = 4096, R2 = 8192 };
static int ev[16], nev; static struct { float lo, hi; } ax[16][ABS_CNT]; static unsigned held, kb; static float stick[4];
static unsigned bit(int c) {
  switch (c) {
    case BTN_DPAD_UP: return UP; case BTN_DPAD_DOWN: return DOWN; case BTN_DPAD_LEFT: return LEFT; case BTN_DPAD_RIGHT: return RIGHT;
    case BTN_EAST: return A; case BTN_SOUTH: return Bb; case BTN_NORTH: return X; case BTN_WEST: case BTN_C: return Y;
    case BTN_TL: return L1; case BTN_TR: return R1; case BTN_TL2: return L2; case BTN_TR2: return R2;
    case BTN_SELECT: case BTN_TRIGGER_HAPPY1: return SELECT; case BTN_START: case BTN_TRIGGER_HAPPY2: return START;
  } return 0;
}
static void pads_open(void) {
  DIR *d = opendir("/dev/input"); struct dirent *e; if (!d) { puts("no /dev/input"); return; }
  while ((e = readdir(d)) && nev < 16) {
    if (strncmp(e->d_name, "event", 5)) continue;
    char p[280], name[128] = "?"; unsigned char keys[KEY_CNT / 8 + 1] = {0}; snprintf(p, sizeof p, "/dev/input/%s", e->d_name);
    int f = open(p, O_RDONLY | O_NONBLOCK); if (f < 0) { printf("%s: %s\n", p, strerror(errno)); continue; }
    ioctl(f, EVIOCGBIT(EV_KEY, sizeof keys), keys); ioctl(f, EVIOCGNAME(sizeof name), name);
    if (!(keys[BTN_SOUTH / 8] >> (BTN_SOUTH % 8) & 1)) { close(f); continue; }
    for (int i = 0; i < ABS_CNT; i++) { struct input_absinfo a; if (ioctl(f, EVIOCGABS(i), &a) >= 0) { ax[nev][i].lo = a.minimum; ax[nev][i].hi = a.maximum; } }
    printf("gamepad: %s (%s)\n", name, p); ev[nev++] = f;
  }
  closedir(d); if (!nev) puts("no gamepad found");
}
static void pads_read(void) {
  static int shown; struct input_event e; static unsigned hat;
  for (int k = 0; k < nev; k++) while (read(ev[k], &e, sizeof e) == sizeof e) {
    if (e.type == EV_KEY) { unsigned b = bit(e.code); if (e.value) held |= b; else held &= ~b; if (e.value == 1 && shown++ < 40) printf("button 0x%x%s\n", e.code, b ? "" : " (unused)"); }
    else if (e.type == EV_ABS && e.code < ABS_CNT) {
      if (e.code == ABS_HAT0X) { hat &= ~(LEFT | RIGHT); hat |= e.value < 0 ? LEFT : e.value > 0 ? RIGHT : 0; held = (held & ~(LEFT | RIGHT)) | (hat & (LEFT | RIGHT)); }
      else if (e.code == ABS_HAT0Y) { hat &= ~(UP | DOWN); hat |= e.value < 0 ? UP : e.value > 0 ? DOWN : 0; held = (held & ~(UP | DOWN)) | (hat & (UP | DOWN)); }
      else { int s = e.code == ABS_X ? 0 : e.code == ABS_Y ? 1 : e.code == ABS_RX ? 2 : e.code == ABS_RY ? 3 : -1; float r = ax[k][e.code].hi - ax[k][e.code].lo; if (s >= 0 && r > 0) stick[s] = (e.value - ax[k][e.code].lo) / r * 2 - 1; }
    }
  }
}
static unsigned keybit(int k) { // for trying it on a computer
  switch (k) { case SDLK_UP: return UP; case SDLK_DOWN: return DOWN; case SDLK_LEFT: return LEFT; case SDLK_RIGHT: return RIGHT; case SDLK_SPACE: return A; case SDLK_f: return Y; case SDLK_RETURN: return START; case SDLK_r: return SELECT; case SDLK_q: return L1; case SDLK_e: return R1; } return 0;
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  const char *shot = getenv("SHOT"); int frames = getenv("FRAMES") ? atoi(getenv("FRAMES")) : 0; // test hooks
  if (SDL_Init(SDL_INIT_VIDEO)) { printf("SDL: %s\n", SDL_GetError()); return 1; }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_DisplayMode dm; if (!frames && !getenv("WINDOW") && !SDL_GetCurrentDisplayMode(0, &dm)) { W = dm.w; H = dm.h; }
  SDL_Window *w = SDL_CreateWindow("Trust issues", 0, 0, W, H, SDL_WINDOW_OPENGL | (frames || getenv("WINDOW") ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP));
  SDL_GLContext g = w ? SDL_GL_CreateContext(w) : NULL; if (!g) { printf("window: %s\n", SDL_GetError()); return 1; }
  SDL_ShowCursor(0); gl_load(); if (!frames) SDL_GL_SetSwapInterval(1);
  SDL_GL_GetDrawableSize(w, &W, &H); printf("screen %dx%d, %s, %s\n", W, H, SDL_GetCurrentVideoDriver(), glGetString(GL_RENDERER));
  vg = nvgCreateGLES2(NVG_ANTIALIAS); if (!vg) { puts("no NanoVG"); return 1; }
  const char *ff[2] = {"data/titan.ttf", "data/nunito.ttf"};
  for (int i = 0; i < 2; i++) { fonts[i] = nvgCreateFont(vg, ff[i], ff[i]); if (fonts[i] < 0) printf("missing %s\n", ff[i]); emk[i] = nvgEmScale(vg, fonts[i]); }
  for (int i = 0; i < 21; i++) { char p[40]; snprintf(p, sizeof p, "data/farm%d.png", i); img[i] = nvgCreateImage(vg, p, 0); int a = 1, b = 1; if (img[i]) nvgImageSize(vg, img[i], &a, &b); else printf("missing %s\n", p); imw[i] = a; imh[i] = b; }
  st[0] = (State){.fill = nvgRGB(0, 0, 0), .stroke = nvgRGB(0, 0, 0), .alpha = 1, .lw = 1, .size = 10, .align = NVG_ALIGN_LEFT, .base = NVG_ALIGN_BASELINE};
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
    SDL_AudioSpec a = {.freq = RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = mix}; dev = SDL_OpenAudioDevice(NULL, 0, &a, NULL, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
  }
  if (!dev) printf("no sound: %s\n", SDL_GetError());
  pads_open();

  JSRuntime *rt = JS_NewRuntime(); JS_SetMaxStackSize(rt, 4 << 20); SDL_RWops *dummy = NULL; (void)dummy;
  js = JS_NewContext(rt); JSValue G = JS_GetGlobalObject(js), cv = JS_NewObject(js), nt = JS_NewObject(js);
  JS_SetPropertyFunctionList(js, cv, canvas, sizeof canvas / sizeof *canvas); JS_SetPropertyFunctionList(js, nt, native, sizeof native / sizeof *native);
  JS_SetPropertyStr(js, nt, "W", JS_NewInt32(js, W)); JS_SetPropertyStr(js, nt, "H", JS_NewInt32(js, H));
  JS_SetPropertyStr(js, G, "CANVAS", cv); JS_SetPropertyStr(js, G, "NATIVE", nt);
  size_t n; char *src = slurp("data/game.js", &n); if (!src) { puts("missing data/game.js"); return 1; }
  nvgBeginFrame(vg, W, H, 1); if (check(JS_Eval(js, src, n, "game.js", JS_EVAL_TYPE_GLOBAL))) return 1; free(src);
  if (getenv("SCRIPT") && (src = slurp(getenv("SCRIPT"), &n))) { if (check(JS_Eval(js, src, n, "script.js", JS_EVAL_TYPE_GLOBAL))) return 1; free(src); } // test hook
  nvgCancelFrame(vg);
  JSValue fn = JS_GetPropertyStr(js, G, "nativeFrame"); int errors = 0, count = 0; Uint64 t0 = SDL_GetPerformanceCounter(), fq = SDL_GetPerformanceFrequency(), tj = 0, tg = 0, mark = t0;
  while (!quit) {
    SDL_Event e; while (SDL_PollEvent(&e)) { if (e.type == SDL_QUIT) quit = 1; if (e.type == SDL_KEYDOWN) kb |= keybit(e.key.keysym.sym); if (e.type == SDL_KEYUP) kb &= ~keybit(e.key.keysym.sym); }
    pads_read(); Uint64 a = SDL_GetPerformanceCounter();
    glViewport(0, 0, W, H); nvgBeginFrame(vg, W, H, 1); sp = 0;
    JSValue arg[6] = {JS_NewFloat64(js, frames ? count * 1000. / 60 : (a - t0) * 1000. / fq), JS_NewInt32(js, held | kb)}; for (int i = 0; i < 4; i++) arg[i + 2] = JS_NewFloat64(js, stick[i]);
    if (check(JS_Call(js, fn, G, 6, arg)) && ++errors > 20) { puts("too many errors"); return 1; }
    Uint64 b = SDL_GetPerformanceCounter(); nvgEndFrame(vg); count++;
    if (shot && count == frames) { unsigned char *px = malloc(W * H * 4); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); FILE *f = fopen(shot, "wb"); fprintf(f, "P6 %d %d 255\n", W, H); for (int y = H - 1; y >= 0; y--) for (int x = 0; x < W; x++) fwrite(px + (y * W + x) * 4, 1, 3, f); fclose(f); free(px); }
    Uint64 d = SDL_GetPerformanceCounter(); SDL_GL_SwapWindow(w); tj += b - a; tg += d - b;
    if (count % 600 == 0) { Uint64 now = SDL_GetPerformanceCounter(); printf("fps %.1f, code %.1f ms, drawing %.1f ms\n", 600. * fq / (now - mark), tj * 1000. / fq / 600, tg * 1000. / fq / 600); tj = tg = 0; mark = now; }
    if (frames && count >= frames) { printf("avg code %.2f ms, %d batches + %d other draws\n", tj * 1000. / fq / (count % 600 ? count % 600 : 600), batchDraws, otherDraws); break; }
  }
  if (dev) SDL_CloseAudioDevice(dev);
  SDL_GL_DeleteContext(g); SDL_DestroyWindow(w); SDL_Quit(); return 0;
}
