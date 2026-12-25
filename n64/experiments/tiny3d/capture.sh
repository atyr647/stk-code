#!/bin/bash
# Log every 3D draw of one race frame: capture.sh TRACK BUILD ASSETS OUTDIR
# Patches three source files, builds, races, and puts them back.
cd "$(dirname "$0")/../../.."; BUILD=$2; ASSETS=$3; S=$(realpath -m "$4"); mkdir -p "$S/capture"
F="lib/irrlicht/source/Irrlicht/COpenGLDriver.cpp lib/irrlicht/source/Irrlicht/CSceneManager.cpp n64/compat/src/sdl_n64.c"
git diff --quiet $F || { echo "files not clean"; exit 1; }
trap "git checkout -q $F" EXIT
python3 - <<'P'
def edit(p, pairs):
    s=open(p,newline='').read(); nl='\r\n' if '\r\n' in s else '\n'; s=s.replace('\r\n','\n')
    for a,b in pairs:
        assert a in s,(p,a); s=s.replace(a,b,1)
    open(p,'w',newline='').write(s.replace('\n',nl))
edit('n64/compat/src/sdl_n64.c',[('static void tex_wrap(GLenum target, GLenum pname, GLint value)\n{','''void stk_cap_hex(const char *tag, const void *data, unsigned len)
{
    const uint8_t *p = data;
    static const char d[] = "0123456789abcdef";
    char line[1025];
    for (unsigned i = 0; i < len; i += 512)
    {
        unsigned n = len - i < 512 ? len - i : 512;
        for (unsigned j = 0; j < n; j++)
        {
            line[2 * j] = d[p[i + j] >> 4];
            line[2 * j + 1] = d[p[i + j] & 15];
        }
        line[2 * n] = 0;
        debugf("CAP %s %s\\n", tag, line);
    }
}

void stk_cap_texture(unsigned name)
{
    static unsigned seen[256];
    static int count;
    for (int i = 0; i < count; i++)
        if (seen[i] == name)
            return;
    if (count < 256)
        seen[count++] = name;
    n64_tex_t *t = tex_find(name, 0);
    if (!t || !t->spr)
    {
        debugf("CAP NOTEX %u\\n", name);
        return;
    }
    debugf("CAP T %u %lu %u %u %d %d\\n", name, (unsigned long)t->spr_bytes,
           t->wrap_s, t->wrap_t, t->src_w, t->src_h);
    stk_cap_hex("S", t->spr, t->spr_bytes);
}

static void tex_wrap(GLenum target, GLenum pname, GLint value)
{''')])
edit('lib/irrlicht/source/Irrlicht/CSceneManager.cpp',[('void CSceneManager::drawAll(u32 flags)\n{','''int stk_cap_active;
void CSceneManager::drawAll(u32 flags)
{
	static int calls;
	stk_cap_active = ++calls == 60;
	struct CapEnd { ~CapEnd() { if (stk_cap_active) debugf("CAP END\\n"); stk_cap_active = 0; } } cap_end;''')])
s=open('lib/irrlicht/source/Irrlicht/CSceneManager.cpp',newline='').read()
i=s.index('namespace irr'); s=s[:i]+'extern "C" void debugf(const char*, ...);\r\n'+s[i:] if '\r\n' in s else s[:i]+'extern "C" void debugf(const char*, ...);\n'+s[i:]
open('lib/irrlicht/source/Irrlicht/CSceneManager.cpp','w',newline='').write(s)
edit('lib/irrlicht/source/Irrlicht/COpenGLDriver.cpp',[
('void COpenGLDriver::setAmbientLight(const SColorf& color)\n{','void COpenGLDriver::setAmbientLight(const SColorf& color)\n{\n	static int said; if (said++ < 20) debugf("CAP A %g %g %g\\n", color.r, color.g, color.b);'),
('	renderArray(indexList, primitiveCount, pType, iType);\n\n	if (MultiTextureExtension)\n	{\n		if (vType==EVT_TANGENTS)','''	static int cap_lit;
	if (stk_cap_active && !cap_lit)
	{
		cap_lit = 1;
		for (u32 i = 0; i < getDynamicLightCount(); i++)
		{
			const SLight& l = getDynamicLight(i);
			debugf("CAP L %d %g %g %g %g %g %g\\n", (int)l.Type, l.Direction.X, l.Direction.Y, l.Direction.Z, l.DiffuseColor.r, l.DiffuseColor.g, l.DiffuseColor.b);
		}
			}
	if (stk_cap_active)
		stkCapture(vertices, vertexCount, indexList, primitiveCount, vType, pType, iType);
	renderArray(indexList, primitiveCount, pType, iType);

	if (MultiTextureExtension)
	{
		if (vType==EVT_TANGENTS)'''),
('void COpenGLDriver::drawVertexPrimitiveList(const void* vertices, u32 vertexCount,','''} } // irr::video
#include <vector>
#include <cstdio>
extern int irr_stk_cap_dummy;
namespace irr { namespace scene { extern int stk_cap_active; } }
extern "C" { void debugf(const char*, ...); void stk_cap_hex(const char*, const void*, unsigned); void stk_cap_texture(unsigned); }
namespace irr { namespace video {
using irr::scene::stk_cap_active;
static void stkCapture(const void* vertices, u32 vertexCount, const void* indexList, u32 primitiveCount,
	E_VERTEX_TYPE vType, scene::E_PRIMITIVE_TYPE pType, E_INDEX_TYPE iType, const core::matrix4* world,
	const core::matrix4* view, const core::matrix4* proj, const SMaterial* mp, unsigned texname, float fog_start, float fog_end, unsigned fog_color);
void COpenGLDriver::drawVertexPrimitiveList(const void* vertices, u32 vertexCount,''')])
s=open('lib/irrlicht/source/Irrlicht/COpenGLDriver.cpp',newline='').read().replace('\r\n','\n')
s=s.replace('stkCapture(vertices, vertexCount, indexList, primitiveCount, vType, pType, iType);','stkCapture(vertices, vertexCount, indexList, primitiveCount, vType, pType, iType, &Matrices[ETS_WORLD], &Matrices[ETS_VIEW], &Matrices[ETS_PROJECTION], &Material, CurrentTexture[0] ? (unsigned)CurrentTexture[0]->getTextureHandler() : 0, FogStart, FogEnd, FogColor.color);')
a='namespace irr { namespace video {\nusing irr::scene::stk_cap_active;'
s=s.replace('extern int irr_stk_cap_dummy;\n','')
body=r'''
static void stkCapture(const void* vertices, u32 vertexCount, const void* indexList, u32 primitiveCount,
	E_VERTEX_TYPE vType, scene::E_PRIMITIVE_TYPE pType, E_INDEX_TYPE iType, const core::matrix4* world,
	const core::matrix4* view, const core::matrix4* proj, const SMaterial* mp, unsigned texname, float fog_start, float fog_end, unsigned fog_color)
{
	if (!vertices) { debugf("CAP SKIP %u\n", primitiveCount); return; }
	std::vector<u32> tri;
	auto idx = [&](u32 i) -> u32 { return iType == EIT_16BIT ? ((const u16*)indexList)[i] : ((const u32*)indexList)[i]; };
	for (u32 i = 0; i < primitiveCount; i++)
	{
		if (pType == scene::EPT_TRIANGLES)
			{ tri.push_back(idx(3*i)); tri.push_back(idx(3*i+1)); tri.push_back(idx(3*i+2)); }
		else if (pType == scene::EPT_TRIANGLE_STRIP)
			{ tri.push_back(idx(i+(i&1))); tri.push_back(idx(i+1-(i&1))); tri.push_back(idx(i+2)); }
		else if (pType == scene::EPT_TRIANGLE_FAN)
			{ tri.push_back(idx(0)); tri.push_back(idx(i+1)); tri.push_back(idx(i+2)); }
		else { debugf("CAP PTYPE %d\n", (int)pType); return; }
	}
	const u32 stride = getVertexPitchFromType(vType);
	std::vector<int> remap(vertexCount, -1);
	std::vector<float> out;
	std::vector<u16> ind;
	int n = 0;
	for (u32 i : tri)
	{
		if (remap[i] < 0)
		{
			remap[i] = n++;
			const S3DVertex& v = *(const S3DVertex*)((const u8*)vertices + (size_t)stride * i);
			const u32 rgba = (v.Color.getRed() << 24) | (v.Color.getGreen() << 16) | (v.Color.getBlue() << 8) | v.Color.getAlpha();
			float f[9] = { v.Pos.X, v.Pos.Y, v.Pos.Z, v.Normal.X, v.Normal.Y, v.Normal.Z, 0, v.TCoords.X, v.TCoords.Y };
			memcpy(&f[6], &rgba, 4);
			out.insert(out.end(), f, f + 9);
		}
		ind.push_back((u16)remap[i]);
	}
	const SMaterial& mat = *mp;
	const unsigned flags = (mat.Lighting ? 2 : 0) | (mat.FogEnable ? 4 : 0) | (mat.BackfaceCulling ? 8 : 0) |
		(mat.FrontfaceCulling ? 16 : 0) | (mat.ZWriteEnable ? 256 : 0) | (mat.ZBuffer ? 64 : 0) | (texname ? 1 : 0);
	if (texname) stk_cap_texture(texname);
	debugf("CAP D %u %u %d %d %d %d %g %g %g %g %u\n", texname, flags, n, (int)ind.size(), (int)mat.MaterialType,
		(int)(mat.MaterialTypeParam * 1000), fog_start, fog_end, 0.f, 0.f, fog_color);
	stk_cap_hex("W", world->pointer(), 64);
	stk_cap_hex("V", view->pointer(), 64);
	stk_cap_hex("P", proj->pointer(), 64);
	stk_cap_hex("X", out.data(), out.size() * 4);
	stk_cap_hex("I", ind.data(), ind.size() * 2);
}
'''
i=s.index(a)+len(a)
j=s.index('void COpenGLDriver::drawVertexPrimitiveList(',i)
s=s[:i]+body+s[j:]
open('lib/irrlicht/source/Irrlicht/COpenGLDriver.cpp','w',newline='').write(s.replace('\n','\r\n'))
P
(cd "$BUILD" && make -j4 > $S/capture_build.log 2>&1) || { grep -m8 -E "error|undefined ref" $S/capture_build.log; exit 1; }
n64/tools/race_bench.sh "$BUILD" "$ASSETS" $1 120 $S/capture >/dev/null
L=$S/capture/race_$1.log
echo "draws $(grep -ac '^CAP D' $L) textures $(grep -ac '^CAP T' $L) end $(grep -ac '^CAP END' $L) skip $(grep -ac 'CAP SKIP\|CAP NOTEX\|CAP PTYPE' $L)"; ls -l $L
