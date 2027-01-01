#!/bin/sh
# Builds "Trust Issues" for 64-bit ARM handhelds (R36S and friends) as a ports folder.
# Usage: ./build.sh WORKDIR    Needs node, python3, git, curl, zip, Playwright for node.
# HOST=1 builds for this computer instead, for testing.
set -e
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"; cd "$1"; w=$PWD
[ -d quickjs ] || git clone -q --depth 1 -b v0.10.1 https://github.com/quickjs-ng/quickjs
[ -d nanovg ] || git clone -q --depth 1 https://github.com/memononen/nanovg
[ -d sdl ] || git clone -q --depth 1 -b release-2.0.10 https://github.com/libsdl-org/SDL sdl
python3 -c 'import ziglang' 2>/dev/null || pip install -q ziglang==0.13.0
python3 -c 'import fontTools' 2>/dev/null || pip install -q fonttools
F=https://raw.githubusercontent.com/google/fonts/main/ofl
[ -s titan.ttf ] || curl -sfL -o titan.ttf $F/titanone/TitanOne-Regular.ttf; [ -s OFL-titan.txt ] || curl -sfL -o OFL-titan.txt $F/titanone/OFL.txt
[ -s nunito.ttf ] || curl -sfL -o nunito.ttf "$F/nunito/Nunito%5Bwght%5D.ttf"; [ -s OFL-nunito.txt ] || curl -sfL -o OFL-nunito.txt $F/nunito/OFL.txt

# NanoVG, plus an ellipse-shaped clip and font sizes measured the way browsers do
mkdir -p src/GLES2 src/KHR; cp nanovg/src/*.h nanovg/src/nanovg.c src/
for f in gl2 gl2ext gl2platform; do sed 's/#include "SDL_opengles2_khrplatform.h"/#include <KHR\/khrplatform.h>/; s/#include "SDL_opengles2_gl2platform.h"/#include <GLES2\/gl2platform.h>/' sdl/include/SDL_opengles2_$f.h > src/GLES2/$f.h; done; cp sdl/include/SDL_opengles2_khrplatform.h src/KHR/khrplatform.h
sed -i "/KHR\/khrplatform.h/d; 1i #include <KHR/khrplatform.h>" src/GLES2/gl2platform.h
cat >> src/nanovg.c <<'X'
void nvgEllipseScissor(NVGcontext* ctx, float x, float y, float a, float b) { nvgScissor(ctx, x - a, y - b, a * 2, b * 2); nvg__getState(ctx)->scissor.extent[1] *= -1; }
float nvgEmScale(NVGcontext* ctx, int f) { stbtt_fontinfo* i = &ctx->fs->fonts[f]->font.font; return stbtt_ScaleForMappingEmToPixels(i, 1) / stbtt_ScaleForPixelHeight(i, 1); }
X
HERE=$here python3 - <<'X'
import re,glob
p='src/nanovg.h';s=open(p).read();k='void nvgResetScissor(NVGcontext* ctx);';assert s.count(k)==1
open(p,'w').write(s.replace(k,k+'\nvoid nvgEllipseScissor(NVGcontext* ctx, float x, float y, float a, float b);\nfloat nvgEmScale(NVGcontext* ctx, int font);'))
p='src/nanovg_gl.h';s=open(p).read();k='		"float scissorMask(vec2 p) {\\n"\n';assert s.count(k)==1
s=s.replace(k,k+'		"	if (scissorExt.y < 0.0) { vec2 e = vec2(scissorExt.x, -scissorExt.y); return clamp(0.5 + (1.0 - length((scissorMat * vec3(p,1.0)).xy / e)) * min(e.x, e.y) * scissorScale.x, 0.0, 1.0); }\\n"\n')
def r(a,b):
    global s
    assert s.count(a)==1,a;s=s.replace(a,b)
k='static void glnvg__renderFill(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe,\n'
i=s.index(k);j=s.index('\tGLNVGcall* call = glnvg__allocCall(gl);',i);s=s[:i]+'#include "batch.h"\n'+s[i:j]+'\tif (bfill(gl, paint, scissor, fringe, paths, npaths)) return;\n'+s[j:]
i=s.index('static void glnvg__renderStroke(');j=s.index('\tGLNVGcall* call = glnvg__allocCall(gl);',i);s=s[:j]+'\tif (bstroke(gl, paint, scissor, fringe, strokeWidth, paths, npaths)) return;\n'+s[j:]
i=s.index('static void glnvg__renderFlush(');s=s[:i]+'static void bupload(GLNVGcontext*); static void bdraw(GLNVGcontext*, GLNVGcall*); static int nbv, nbc, otherDraws;\n'+s[i:]
r('\t\tglBindBuffer(GL_ARRAY_BUFFER, gl->vertBuf);\n\t\tglBufferData','\t\tbupload(gl);\n\t\tglBindBuffer(GL_ARRAY_BUFFER, gl->vertBuf);\n\t\tglBufferData')
r('\t\t\tif (call->type == GLNVG_FILL)\n','\t\t\tif (call->type == 99) bdraw(gl, call); else otherDraws++;\n\t\t\tif (call->type == GLNVG_FILL)\n')
s=s.replace('\tgl->nuniforms = 0;\n}','\tgl->nuniforms = 0; nbv = nbc = 0;\n}').replace('static void glnvg__renderCancel(void* uptr) {','static int nbv, nbc;\nstatic void glnvg__renderCancel(void* uptr) {',1)
open(p,'w').write(s)
import os
names=sorted(set(re.findall(r'\b(gl[A-Z]\w+)\s*\(',s+open(os.environ['HERE']+'/main.c').read()+open(os.environ['HERE']+'/batch.h').read())))
h=open('sdl/include/SDL_opengles2_gl2.h').read()
names=[n for n in names if re.search(r'\b'+n+r'\s*\(',h)]
o=''.join('static __typeof__(&%s) p_%s;\n#define %s p_%s\n'%(n,n,n,n) for n in names)
o+='static void gl_load(void) {\n'+''.join('  *(void**)&p_%s = SDL_GL_GetProcAddress("%s");\n'%(n,n) for n in names)+'}\n'
open('src/gl_load.h','w').write(o)
X
I="-Isrc -Iquickjs -Isdl/include -I$here"
Q="quickjs/quickjs.c quickjs/libregexp.c quickjs/libunicode.c quickjs/cutils.c $([ -f quickjs/xsum.c ] && echo quickjs/xsum.c)"
# a stand-in for SDL2, so the real one on the handheld is used at run time
sym=$(grep -oh '\bSDL_[A-Z][A-Za-z_]*(' "$here/main.c" src/gl_load.h | tr -d '(' | sort -u); for f in $sym; do echo "void $f(void){}"; done > src/sdlstub.c
if [ -n "$HOST" ]; then T=x86_64-linux-gnu.2.27; M=; O=host; else T=aarch64-linux-gnu.2.27; M=-mcpu=cortex_a35; O=arm; fi
mkdir -p $O; Z="python3 -m ziglang cc -target $T $M -O2 -fno-sanitize=all"
$Z -shared -Wl,-soname,libSDL2-2.0.so.0 -o $O/libSDL2.so src/sdlstub.c
$Z $I -D_GNU_SOURCE -DNDEBUG -ffast-math -w -c "$here/main.c" -o $O/main.o &
$Z $I -D_GNU_SOURCE -DNDEBUG -w -c src/nanovg.c -o $O/nanovg.o &
for f in $Q; do $Z $I -D_GNU_SOURCE -DNDEBUG -w -c $f -o $O/$(basename $f .c).o & done; wait
$Z -s -o $O/trustissues $O/*.o $O/libSDL2.so -lm -lpthread -ldl

D=$w/$O/pack/trustissues; rm -rf "$w/$O/pack"; mkdir -p "$D/data"; cp $O/trustissues "$D/"
[ -s farms/farm20.png ] || { mkdir -p farms; node "$here/bake.js" farms; }; cp farms/*.png "$D/data/"
node "$here/pack.js" "$D/data/game.js"
python3 - <<X
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
import string
for a,b in(('titan','titan'),('nunito','nunito')):
    f=TTFont(a+'.ttf')
    if 'fvar' in f: f=instancer.instantiateVariableFont(f,{'wght':800})
    o=subset.Options();o.layout_features=['kern'];s=subset.Subsetter(o);s.populate(unicodes=list(range(32,127))+[0xa0,0x2019,0x2026]);s.subset(f);f.save('$D/data/'+b+'.ttf')
X
mkdir -p "$D/licenses"; cp OFL-titan.txt OFL-nunito.txt "$D/licenses/"; cp quickjs/LICENSE "$D/licenses/quickjs.txt"; cp nanovg/LICENSE.txt "$D/licenses/nanovg.txt"
cp "$here/Trust Issues.sh" "$w/$O/pack/"; cp "$here/README.txt" "$D/"
cd "$w/$O/pack"; [ -n "$HOST" ] || { rm -f "$w/trust-issues-r36s.zip"; zip -qr9 "$w/trust-issues-r36s.zip" .; ls -l "$w/trust-issues-r36s.zip"; }
