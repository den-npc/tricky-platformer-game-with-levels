// Draws runs of plain-coloured shapes with one GPU command instead of one or more per shape.
// Colours travel with the corners, so only a change of clip or a picture breaks a run.
#define GLNVG_BATCH 99
typedef struct { float x, y, u, v, m; unsigned char c[4]; } BVert;
typedef struct { float mat[9], ext[2], scale[2]; } BClip;
static BVert *bv; static int nbv, capbv, batchDraws, otherDraws;
static BClip *bc; static int nbc, capbc;
static GLuint bprog, bbuf; static GLint bloc[5];
static BVert *bverts(int n) {
  if (nbv + n > capbv) { capbv = (nbv + n) * 3 / 2 + 4096; bv = realloc(bv, capbv * sizeof *bv); }
  BVert *r = bv + nbv; nbv += n; return r;
}
static inline void bset(BVert *d, const NVGvertex *s, float m, const unsigned char *c) { d->x = s->x; d->y = s->y; d->u = s->u; d->v = s->v; d->m = m; memcpy(d->c, c, 4); }
static void bstrip(const NVGvertex *v, int n, float m, const unsigned char *c) {
  if (n < 3) return; BVert *d = bverts((n - 2) * 3);
  for (int i = 2; i < n; i++, d += 3) { bset(d, v + i - 2, m, c); bset(d + 1, v + i - 1, m, c); bset(d + 2, v + i, m, c); }
}
static float bside(const NVGvertex *a, const NVGvertex *b, const NVGvertex *c) { return (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x); }
// cut a simple outline into triangles; returns 0 if it crosses itself or is too long
static int bears(const NVGvertex *v, int n, int *out) {
  int id[96], k = 0; float area = 0; if (n > 96) return 0;
  for (int i = 0; i < n; i++) { const NVGvertex *a = v + i, *b = v + (i + 1) % n; area += a->x * b->y - b->x * a->y; id[i] = i; }
  float s = area < 0 ? -1 : 1;
  while (n > 3) {
    int cut = 0;
    for (int i = 0; i < n && !cut; i++) {
      int p = id[(i + n - 1) % n], q = id[i], r = id[(i + 1) % n]; float ar = bside(v + p, v + q, v + r) * s;
      if (ar < -1e-4f) continue;
      int ok = 1;
      if (ar > 1e-4f) for (int j = 0; j < n && ok; j++) { int t = id[j]; if (t == p || t == q || t == r) continue;
        if (bside(v + p, v + q, v + t) * s >= 0 && bside(v + q, v + r, v + t) * s >= 0 && bside(v + r, v + p, v + t) * s >= 0) ok = 0; }
      if (!ok) continue;
      out[k++] = p; out[k++] = q; out[k++] = r; memmove(id + i, id + i + 1, (n - i - 1) * sizeof(int)); n--; cut = 1;
    }
    if (!cut) return 0;
  }
  out[k++] = id[0]; out[k++] = id[1]; out[k++] = id[2]; return k;
}
static int bplain(const NVGpaint *p, unsigned char *c) {
  if (p->image || memcmp(&p->innerColor, &p->outerColor, sizeof(NVGcolor))) return 0;
  float a = p->innerColor.a; c[0] = p->innerColor.r * a * 255 + .5f; c[1] = p->innerColor.g * a * 255 + .5f; c[2] = p->innerColor.b * a * 255 + .5f; c[3] = a * 255 + .5f; return 1;
}
static void bcall(GLNVGcontext *gl, NVGscissor *s, float fringe, int from) {
  BClip k; memset(&k, 0, sizeof k); float inv[6];
  if (s->extent[0] < -0.5f || (s->extent[1] < -0.5f && s->extent[0] < .5f)) { k.ext[0] = k.ext[1] = 1; k.scale[0] = k.scale[1] = 1; }
  else {
    nvgTransformInverse(inv, s->xform); k.mat[0] = inv[0]; k.mat[1] = inv[1]; k.mat[3] = inv[2]; k.mat[4] = inv[3]; k.mat[6] = inv[4]; k.mat[7] = inv[5]; k.mat[8] = 1; k.ext[0] = s->extent[0]; k.ext[1] = s->extent[1];
    k.scale[0] = sqrtf(s->xform[0] * s->xform[0] + s->xform[2] * s->xform[2]) / fringe; k.scale[1] = sqrtf(s->xform[1] * s->xform[1] + s->xform[3] * s->xform[3]) / fringe;
  }
  GLNVGcall *l = gl->ncalls ? &gl->calls[gl->ncalls - 1] : NULL;
  if (l && l->type == GLNVG_BATCH && !memcmp(&bc[l->image], &k, sizeof k)) { l->triangleCount += nbv - from; return; }
  GLNVGcall *c = glnvg__allocCall(gl); if (!c) { nbv = from; return; }
  if (nbc == capbc) { capbc = capbc * 2 + 32; bc = realloc(bc, capbc * sizeof *bc); }
  bc[nbc] = k; c->type = GLNVG_BATCH; c->image = nbc++; c->triangleOffset = from; c->triangleCount = nbv - from;
  NVGcompositeOperationState o = {NVG_ONE, NVG_ONE_MINUS_SRC_ALPHA, NVG_ONE, NVG_ONE_MINUS_SRC_ALPHA}; c->blendFunc = glnvg__blendCompositeOperation(o);
}
static int bfill(GLNVGcontext *gl, NVGpaint *p, NVGscissor *s, float fringe, const NVGpath *path, int n) {
  unsigned char c[4]; if (!bplain(p, c)) return 0;
  int from = nbv, tri[300], solid = c[3] == 255; if (!solid && !(n == 1 && path[0].convex)) return 0;
  for (int i = 0; i < n; i++) {
    const NVGvertex *f = path[i].fill; int m = path[i].nfill; if (m < 3) continue;
    if (path[i].convex) { BVert *d = bverts((m - 2) * 3); for (int j = 2; j < m; j++, d += 3) { bset(d, f, 1, c); bset(d + 1, f + j - 1, 1, c); bset(d + 2, f + j, 1, c); } }
    else { int k = bears(f, m, tri); if (!k) { nbv = from; return 0; } BVert *d = bverts(k); for (int j = 0; j < k; j++) bset(d + j, f + tri[j], 1, c); }
    bstrip(path[i].stroke, path[i].nstroke, 1, c);
  }
  if (nbv > from) bcall(gl, s, fringe, from);
  return 1;
}
static int bstroke(GLNVGcontext *gl, NVGpaint *p, NVGscissor *s, float fringe, float w, const NVGpath *path, int n) {
  unsigned char c[4]; if (!bplain(p, c)) return 0; int from = nbv;
  for (int i = 0; i < n; i++) bstrip(path[i].stroke, path[i].nstroke, (w * .5f + fringe * .5f) / fringe, c);
  if (nbv > from) bcall(gl, s, fringe, from);
  return 1;
}
static GLuint bshader(GLenum t, const char *s) {
  GLuint h = glCreateShader(t); GLint ok; char e[400] = ""; glShaderSource(h, 1, &s, NULL); glCompileShader(h); glGetShaderiv(h, GL_COMPILE_STATUS, &ok);
  if (!ok) { glGetShaderInfoLog(h, sizeof e, NULL, e); printf("shader: %s\n", e); } return h;
}
static void bupload(GLNVGcontext *gl) {
  if (!bprog) {
    bprog = glCreateProgram();
    glAttachShader(bprog, bshader(GL_VERTEX_SHADER, "uniform vec2 view; attribute vec2 p; attribute vec3 t; attribute vec4 c; varying vec2 fp; varying vec3 ft; varying vec4 fc;\n"
      "void main(){ fp=p; ft=t; fc=c; gl_Position=vec4(2.0*p.x/view.x-1.0,1.0-2.0*p.y/view.y,0,1); }"));
    glAttachShader(bprog, bshader(GL_FRAGMENT_SHADER, "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
      "uniform mat3 mat; uniform vec2 ext; uniform vec2 sca; varying vec2 fp; varying vec3 ft; varying vec4 fc;\n"
      "void main(){ vec2 q=(mat*vec3(fp,1.0)).xy; float k;\n"
      " if(ext.y<0.0){ vec2 e=vec2(ext.x,-ext.y); k=clamp(0.5+(1.0-length(q/e))*min(e.x,e.y)*sca.x,0.0,1.0); }\n"
      " else { vec2 s=clamp(vec2(0.5)-(abs(q)-ext)*sca,0.0,1.0); k=s.x*s.y; }\n"
      " gl_FragColor=fc*(min(1.0,(1.0-abs(ft.x*2.0-1.0))*ft.z)*min(1.0,ft.y)*k); }"));
    glBindAttribLocation(bprog, 0, "p"); glBindAttribLocation(bprog, 1, "t"); glBindAttribLocation(bprog, 2, "c"); glLinkProgram(bprog);
    const char *u[] = {"view", "mat", "ext", "sca"}; for (int i = 0; i < 4; i++) bloc[i] = glGetUniformLocation(bprog, u[i]);
    glGenBuffers(1, &bbuf);
  }
  glBindBuffer(GL_ARRAY_BUFFER, bbuf); glBufferData(GL_ARRAY_BUFFER, nbv * sizeof *bv, bv, GL_STREAM_DRAW); batchDraws = otherDraws = 0;
}
static void bdraw(GLNVGcontext *gl, GLNVGcall *c) {
  BClip *k = &bc[c->image]; batchDraws++;
  glUseProgram(bprog); glDisable(GL_CULL_FACE); glBindBuffer(GL_ARRAY_BUFFER, bbuf); glEnableVertexAttribArray(2);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof *bv, (void *)0); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof *bv, (void *)8); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof *bv, (void *)20);
  glUniform2fv(bloc[0], 1, gl->view); glUniformMatrix3fv(bloc[1], 1, GL_FALSE, k->mat); glUniform2fv(bloc[2], 1, k->ext); glUniform2fv(bloc[3], 1, k->scale);
  glDrawArrays(GL_TRIANGLES, c->triangleOffset, c->triangleCount);
  glDisableVertexAttribArray(2); glEnable(GL_CULL_FACE); glUseProgram(gl->shader.prog); glBindBuffer(GL_ARRAY_BUFFER, gl->vertBuf);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(NVGvertex), (void *)0); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(NVGvertex), (void *)8);
}
