// ndskit runtime — the rendering engine on the host's GPU (OpenGL 4.5).
//
// A frame's polygons (render3d.h) are drawn into a target of 256x192 times
// the scale: at 1 to compare with the DS, higher in the window. The screen
// positions are the exact ones the geometry engine computed (at scale 1 the
// DS's own, rounded as it rounds them); colours and texture coordinates are
// interpolated with perspective at each pixel's top left corner, as the DS
// does (texture coordinates kept in 1/16 texel); depth is z/w linearly
// across the screen, or w (SWAP_BUFFERS bit 1).
//
// Textures are not decoded on the CPU: the texture and texture-palette
// slots are uploaded whole each frame (608 KiB) and the fragment shader
// reads them as the DS's texture unit does: the seven formats, 4x4
// compressed included, repeat, flip and clamp, colour 0 transparent. The
// shader then works in the DS's integers: 6-bit colours, 5-bit alpha, the
// modulation, decal, toon and highlight modes, the alpha test.
//
// Order: the opaque polygons, then the translucent ones blended (when
// DISP3DCNT enables it), their depth written by POLYGON_ATTR bit 11; the
// rendering engine's sort is the geometry engine's (gx.cpp). Wireframe
// polygons (alpha 0) are drawn as lines. Fog follows, in a pass over the
// picture: each pixel's fog flag (POLYGON_ATTR bit 15; a translucent pixel
// keeps it only where the pixel under it had it) and its depth.
//
// Shadow polygons (mode 3) through the stencil: a mask (polygon ID 0) marks
// where it fails the depth test, the shadows then draw, blended, only there;
// a shadow skips
// pixels of its own polygon ID, and a translucent polygon the pixels one of its own ID drew. Edge marking, the
// equal depth test and these rules are nds-nx's Switch renderer's (platform/switch/display_dk.cpp), for GL.
//
// Not yet: anti-aliasing, the clear image; a translucent pixel over a clear pixel of alpha 0 is blended with
// the clear colour, where the DS writes it as it is.
//
// NDSKIT_POLYS=1 in the environment prints each frame's polygons as they
// are drawn (their attributes, screen positions, texture coordinates, w).
#include "gl.h"
#include "nds.h"
#include "render3d.h"
#include "../nds-nx/platform/switch/edges.h"
#include "../nds-nx/platform/switch/depth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <vector>

namespace {

// On OpenGL ES 3.0 (ES defined; android/gl_es.h changes the declarations) there is no noperspective: what goes linearly
// across the screen goes multiplied by w and is divided back at the pixel (gl_FragCoord.w is 1/w). Nor
// interpolateAtOffset: v/w and 1/w are linear, so half a pixel away they are their derivatives away. Nor
// texture buffers: the bytes are a 1024x512 texture and the palette a 256x192 one.
const char* kVS = R"(#version 410 core
#ifdef ES
#define LINEAR(v) ((v) * a_pos.w)
#else
#define LINEAR(v) (v)
#endif
layout(location = 0) in vec4 a_pos;     // screen x, y (pixels, y down), z/w depth (0-1), w (> 0)
layout(location = 1) in vec3 a_col;     // 0-31
layout(location = 2) in vec2 a_tc;      // texels
layout(location = 3) in float a_wraw;   // w as the DS keeps it (20.12, as an integer)
layout(location = 4) in uvec4 a_poly;   // POLYGON_ATTR, TEXIMAGE_PARAM, PLTT_BASE, flags
layout(location = 5) in vec4 a_side;    // the distance to the polygon's own sides (edges.h)
layout(location = 6) in float a_side4;
noperspective out vec4 v_side;
noperspective out float v_side4;
out vec3 v_col;
out vec2 v_tc;
out float v_wraw;
noperspective out float v_z;
flat out uvec4 v_poly;
void main() {
    float w = a_pos.w;
    gl_Position = vec4((a_pos.x / 128.0 - 1.0) * w, (1.0 - a_pos.y / 96.0) * w, 0.0, w);
    v_col = a_col;
    v_tc = a_tc;
    v_wraw = a_wraw;
    v_z = LINEAR(a_pos.z);
    v_poly = a_poly;
    v_side = LINEAR(a_side);
    v_side4 = LINEAR(a_side4);
}
)";

const char* kFS = R"(#version 410 core
#ifdef ES
#define LINEAR(v) ((v) * gl_FragCoord.w)
#define FETCH_TEX(a) texelFetch(u_tex, ivec2(int((a) & 1023u), int((a) >> 10)), 0).r
#define FETCH_PAL(i) texelFetch(u_pal, ivec2(int((i) & 255u), int((i) >> 8)), 0).r
#define CORNER(v) (((v) * fw + (dFdy((v) * fw) - dFdx((v) * fw)) * 0.5) / max(fw + (dFdy(fw) - dFdx(fw)) * 0.5, 1e-9))
#else
#define LINEAR(v) (v)
#define FETCH_TEX(a) texelFetch(u_tex, int(a)).r
#define FETCH_PAL(i) texelFetch(u_pal, int(i)).r
#define CORNER(v) interpolateAtOffset(v, vec2(-0.5, 0.5))
#endif
in vec3 v_col;
in vec2 v_tc;
in float v_wraw;
noperspective in float v_z;
flat in uvec4 v_poly;
noperspective in vec4 v_side;
noperspective in float v_side4;
uniform usamplerBuffer u_tex;   // the texture slots, bytes
uniform usamplerBuffer u_pal;   // the texture-palette slots, halfwords
uniform uint u_disp;                                // DISP3DCNT
uniform uint u_alpharef;
uniform uint u_wbuf;
uniform uint u_toon[32];
layout(location = 0) out vec4 o_col;
layout(location = 1) out vec4 o_attr;               // r: the fog flag, g: the polygon ID, b: on a side

uint rd8(uint a) { return FETCH_TEX(a & 0x7FFFFu); }
uint rd16(uint a) { return rd8(a) | rd8(a + 1u) << 8; }
uint rd32(uint a) { return rd16(a) | rd16(a + 2u) << 16; }
uint pal(uint i) { return FETCH_PAL(i % 0xC000u); }
uint c6(uint c5) { return c5 == 0u ? 0u : c5 * 2u + 1u; }
uvec3 rgb6(uint c) { return uvec3(c6(c & 31u), c6(c >> 5 & 31u), c6(c >> 10 & 31u)); }

int wrap(int v, int size, bool rep, bool flip) {
    if (!rep) return clamp(v, 0, size - 1);
    if (flip) {
        int m = v & (2 * size - 1);
        return m >= size ? 2 * size - 1 - m : m;
    }
    return v & (size - 1);
}

// a texel: rgb 0-63, alpha 0-31
uvec4 texel(uint p, uint pb, ivec2 st) {
    int w = 8 << int(p >> 20 & 7u), h = 8 << int(p >> 23 & 7u);
    int s = wrap(st.x, w, (p & 0x10000u) != 0u, (p & 0x40000u) != 0u);
    int t = wrap(st.y, h, (p & 0x20000u) != 0u, (p & 0x80000u) != 0u);
    uint fmt = p >> 26 & 7u;
    uint addr = (p & 0xFFFFu) << 3;
    uint i = uint(t * w + s);
    bool tr0 = (p & 0x20000000u) != 0u;
    uint pbase = pb << 3;                              // in halfwords: PLTT_BASE x 16 bytes
    if (fmt == 1u) {                                   // A3I5
        uint b = rd8(addr + i);
        uint a = b >> 5;
        return uvec4(rgb6(pal(pbase + (b & 31u))), a * 4u + (a >> 1));
    }
    if (fmt == 2u) {                                   // 4 colours
        uint x = rd8(addr + i / 4u) >> (2u * (i & 3u)) & 3u;
        if (tr0 && x == 0u) return uvec4(0u);
        return uvec4(rgb6(pal((pb << 2) + x)), 31u);
    }
    if (fmt == 3u) {                                   // 16 colours
        uint x = rd8(addr + i / 2u) >> (4u * (i & 1u)) & 15u;
        if (tr0 && x == 0u) return uvec4(0u);
        return uvec4(rgb6(pal(pbase + x)), 31u);
    }
    if (fmt == 4u) {                                   // 256 colours
        uint x = rd8(addr + i);
        if (tr0 && x == 0u) return uvec4(0u);
        return uvec4(rgb6(pal(pbase + x)), 31u);
    }
    if (fmt == 5u) {                                   // 4x4 compressed: blocks in slot 0 or 2, their palette words in slot 1
        uint blk = addr + uint((t >> 2) * (w >> 2) + (s >> 2)) * 4u;
        uint x = rd32(blk) >> (uint(t & 3) * 8u + uint(s & 3) * 2u) & 3u;
        uint slot = blk >> 17;
        uint ia = 0x20000u + ((blk & 0x1FFFFu) >> 1) + (slot == 2u ? 0x10000u : 0u);
        uint pw = rd16(ia);
        uint base = pbase + (pw & 0x3FFFu) * 2u;
        uint mode = pw >> 14;
        uvec3 a = rgb6(pal(base)), b = rgb6(pal(base + 1u));
        if (x == 0u) return uvec4(a, 31u);
        if (x == 1u) return uvec4(b, 31u);
        if (mode == 0u) return x == 2u ? uvec4(rgb6(pal(base + 2u)), 31u) : uvec4(0u);
        if (mode == 1u) return x == 2u ? uvec4((a + b) / 2u, 31u) : uvec4(0u);
        if (mode == 2u) return uvec4(rgb6(pal(base + x)), 31u);
        return x == 2u ? uvec4((a * 5u + b * 3u) / 8u, 31u) : uvec4((a * 3u + b * 5u) / 8u, 31u);
    }
    if (fmt == 6u) {                                   // A5I3
        uint b = rd8(addr + i);
        return uvec4(rgb6(pal(pbase + (b & 7u))), b >> 3);
    }
    uint c = rd16(addr + i * 2u);                      // direct colour
    return uvec4(rgb6(c), (c & 0x8000u) != 0u ? 31u : 0u);
}

void main() {
    uint attr = v_poly.x, tp = v_poly.y;
    uint mode = attr >> 4 & 3u;
    uint pa = attr >> 16 & 31u;
    if (pa == 0u) pa = 31u;                            // wireframe: drawn as lines, opaque
    // the DS interpolates at a pixel's top left corner, GL at its centre (y up here)
    float fw = gl_FragCoord.w;
    vec3 col = CORNER(v_col);
    vec2 tc = CORNER(v_tc);
    uvec3 vc = uvec3(clamp(floor(col * 2.0), 0.0, 63.0));
    uvec3 rgb;
    uint a;
    if (mode == 2u) {
        uint tc = u_toon[vc.r >> 1];
        if ((u_disp & 2u) != 0u) vc = uvec3(vc.r);    // highlight: the red component as grey, the table added after
        else vc = rgb6(tc);
    }
    bool textured = (u_disp & 1u) != 0u && (tp >> 26 & 7u) != 0u;
    if (textured) {
        uvec4 t = texel(tp, v_poly.z, ivec2(floor(tc * 16.0 + 1.0 / 64.0)) >> 4);   // the DS keeps 1/16 texel
        if (mode == 1u) {
            if (t.a == 0u) rgb = vc;
            else if (t.a == 31u) rgb = t.rgb;
            else rgb = (t.rgb * t.a + vc * (31u - t.a)) >> 5;
            a = pa;
        } else {
            rgb = ((t.rgb + 1u) * (vc + 1u) - 1u) >> 6;
            a = ((t.a + 1u) * (pa + 1u) - 1u) >> 5;
        }
    } else {
        rgb = vc;
        a = pa;
    }
    if (mode == 2u && (u_disp & 2u) != 0u) rgb = min(rgb + rgb6(u_toon[vc.r >> 1]), uvec3(63u));
    if (a == 0u) discard;
    if ((u_disp & 4u) != 0u && a <= u_alpharef) discard;
    if (v_poly.w == 1u && a < 31u) discard;            // the opaque pixels of a translucent polygon of alpha 31 ...
    if (v_poly.w == 2u && a >= 31u) discard;           // ... and then its others
    o_col = vec4(vec3(rgb) / 63.0, float(a) / 31.0);
    float side = LINEAR(min(min(min(v_side.x, v_side.y), min(v_side.z, v_side.w)), v_side4)) < 1.0 ? 1.0 : 0.0;
    o_attr = vec4((attr & 0x8000u) != 0u ? 1.0 : 0.0, float(attr >> 24 & 63u) / 63.0, side, 1.0);
    gl_FragDepth = u_wbuf != 0u ? clamp(v_wraw / 16777215.0, 0.0, 1.0) : LINEAR(v_z);
}
)";

const char* kFullVS = R"(#version 410 core
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    gl_Position = vec4(p, 0.0, 1.0);
}
)";

// Fog, as the DS applies it after drawing: by the depth of each pixel whose
// fog flag is set, a density from FOG_TABLE (32 steps of 0x400 >> FOG_SHIFT
// from FOG_OFFSET, interpolated), the fog colour blended in by it (or only
// its alpha, DISP3DCNT bit 6).
const char* kFogFS = R"(#version 410 core
uniform sampler2D u_col;
uniform sampler2D u_attr;
uniform sampler2D u_depth;
uniform uint u_disp;
uniform uint u_wbuf;
uniform uint u_fogcol;
uniform uint u_fogoff;
uniform uint u_table[32];
uniform uint u_edge[8];
uniform uint u_clear_id;
uniform float u_clear_depth;
uniform int u_scale;
layout(location = 0) out vec4 o_col;
uint c6(uint c5) { return c5 == 0u ? 0u : c5 * 2u + 1u; }
uint id_at(ivec2 q, out float d) {
    ivec2 size = textureSize(u_attr, 0);
    if (q.x < 0 || q.y < 0 || q.x >= size.x || q.y >= size.y) { d = u_clear_depth; return u_clear_id; }
    d = texelFetch(u_depth, q, 0).r;
    return uint(round(texelFetch(u_attr, q, 0).g * 63.0));
}
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 c = texelFetch(u_col, p, 0);
    vec4 at = texelFetch(u_attr, p, 0);
    if ((u_disp & 0x20u) != 0u && at.b > 0.5) {
        float d, dn;
        uint id = id_at(p, d);
        bool edge = false;
        for (int k = 0; k < 4; ++k) {
            ivec2 o = k == 0 ? ivec2(-u_scale, 0) : k == 1 ? ivec2(u_scale, 0) : k == 2 ? ivec2(0, -u_scale) : ivec2(0, u_scale);
            uint n = id_at(p + o, dn);
            if (n != id && d < dn) edge = true;
        }
        if (edge) {
            uint e = u_edge[id >> 3];
            c.rgb = vec3(c6(e & 31u), c6(e >> 5 & 31u), c6(e >> 10 & 31u)) / 63.0;
        }
    }
    o_col = c;
    if ((u_disp & 0x80u) == 0u || at.r < 0.5) return;
    float d = texelFetch(u_depth, p, 0).r;
    uint z = u_wbuf != 0u ? uint(clamp(d * 16777215.0, 0.0, 16777215.0))
                          : uint(clamp(((d * 2.0 - 1.0) * 16384.0 + 16383.0) * 512.0, 0.0, 16777215.0));
    uint off = u_fogoff * 0x200u, id = 0u, frac = 0u;
    if (z >= off) {
        uint q = ((z - off) >> 2) << (u_disp >> 8 & 15u);
        id = q >> 17;
        frac = q & 0x1FFFFu;
        if (id >= 32u) { id = 32u; frac = 0u; }
    }
    // the table as the DS reads it: its first entry before the first step, its last after the last
    uint d0 = u_table[id == 0u ? 0u : min(id - 1u, 31u)], d1 = u_table[min(id, 31u)];
    uint den = (d0 * (0x20000u - frac) + d1 * frac) >> 17;
    if (den >= 127u) den = 128u;
    uvec3 rgb = uvec3(round(c.rgb * 63.0));
    uint a = uint(round(c.a * 31.0));
    uvec3 frgb = uvec3(c6(u_fogcol & 31u), c6(u_fogcol >> 5 & 31u), c6(u_fogcol >> 10 & 31u));
    uint fa = u_fogcol >> 16 & 31u;
    if ((u_disp & 0x40u) == 0u) rgb = (frgb * den + rgb * (128u - den)) >> 7;
    a = (fa * den + a * (128u - den)) >> 7;
    o_col = vec4(vec3(rgb) / 63.0, float(a) / 31.0);
}
)";

struct Vtx {
    float pos[4];
    float col[3];
    float tc[2];
    float wraw;
    uint32_t poly[4];
    float side[kEdgeSides];
};

GLuint prog, vao, vbo, texbuf, palbuf, textex, paltex, fog_prog, empty_vao;
size_t vbo_cap;
GLint loc_disp, loc_alpharef, loc_wbuf, loc_toon;
GLint fl_disp, fl_wbuf, fl_col, fl_off, fl_table, fl_edge, fl_id, fl_depth, fl_scale;

}  // namespace

bool render_init() {
    prog = gl_program(kVS, kFS);
    if (!prog) return false;
    loc_disp = glGetUniformLocation(prog, "u_disp");
    loc_alpharef = glGetUniformLocation(prog, "u_alpharef");
    loc_wbuf = glGetUniformLocation(prog, "u_wbuf");
    loc_toon = glGetUniformLocation(prog, "u_toon");
    fog_prog = gl_program(kFullVS, kFogFS);
    if (!fog_prog) return false;
    fl_disp = glGetUniformLocation(fog_prog, "u_disp");
    fl_wbuf = glGetUniformLocation(fog_prog, "u_wbuf");
    fl_col = glGetUniformLocation(fog_prog, "u_fogcol");
    fl_off = glGetUniformLocation(fog_prog, "u_fogoff");
    fl_table = glGetUniformLocation(fog_prog, "u_table");
    fl_edge = glGetUniformLocation(fog_prog, "u_edge");
    fl_id = glGetUniformLocation(fog_prog, "u_clear_id");
    fl_depth = glGetUniformLocation(fog_prog, "u_clear_depth");
    fl_scale = glGetUniformLocation(fog_prog, "u_scale");
    glCreateVertexArrays(1, &empty_vao);
    glCreateVertexArrays(1, &vao);
    glCreateBuffers(1, &vbo);
    vbo_cap = 1 << 20;
    glNamedBufferData(vbo, (GLsizeiptr)vbo_cap, nullptr, GL_STREAM_DRAW);
    glVertexArrayVertexBuffer(vao, 0, vbo, 0, sizeof(Vtx));
    glEnableVertexArrayAttrib(vao, 0);
    glVertexArrayAttribFormat(vao, 0, 4, GL_FLOAT, GL_FALSE, offsetof(Vtx, pos));
    glEnableVertexArrayAttrib(vao, 1);
    glVertexArrayAttribFormat(vao, 1, 3, GL_FLOAT, GL_FALSE, offsetof(Vtx, col));
    glEnableVertexArrayAttrib(vao, 2);
    glVertexArrayAttribFormat(vao, 2, 2, GL_FLOAT, GL_FALSE, offsetof(Vtx, tc));
    glEnableVertexArrayAttrib(vao, 3);
    glVertexArrayAttribFormat(vao, 3, 1, GL_FLOAT, GL_FALSE, offsetof(Vtx, wraw));
    glEnableVertexArrayAttrib(vao, 4);
    glVertexArrayAttribIFormat(vao, 4, 4, GL_UNSIGNED_INT, offsetof(Vtx, poly));
    glEnableVertexArrayAttrib(vao, 5);
    glVertexArrayAttribFormat(vao, 5, 4, GL_FLOAT, GL_FALSE, offsetof(Vtx, side));
    glEnableVertexArrayAttrib(vao, 6);
    glVertexArrayAttribFormat(vao, 6, 1, GL_FLOAT, GL_FALSE, offsetof(Vtx, side) + 16);
    for (int i = 0; i < 7; ++i) glVertexArrayAttribBinding(vao, i, 0);
#ifdef __ANDROID__
    glCreateTextures(GL_TEXTURE_2D, 1, &textex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8UI, 1024, 512);
    glCreateTextures(GL_TEXTURE_2D, 1, &paltex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R16UI, 256, 192);
    for (GLuint t : {textex, paltex}) { glTextureParameteri(t, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTextureParameteri(t, GL_TEXTURE_MAG_FILTER, GL_NEAREST); }
    return true;
#else
    glCreateBuffers(1, &texbuf);
    glNamedBufferData(texbuf, 0x80000, nullptr, GL_STREAM_DRAW);
    glCreateBuffers(1, &palbuf);
    glNamedBufferData(palbuf, 0x18000, nullptr, GL_STREAM_DRAW);
    glCreateTextures(GL_TEXTURE_BUFFER, 1, &textex);
    glTextureBuffer(textex, GL_R8UI, texbuf);
    glCreateTextures(GL_TEXTURE_BUFFER, 1, &paltex);
    glTextureBuffer(paltex, GL_R16UI, palbuf);
    return true;
#endif
}

void render_target(GlTarget& t, int scale) {
    if (t.fbo && t.scale == scale) return;
    if (t.fbo) {
        glDeleteFramebuffers(1, &t.fbo);
        glDeleteFramebuffers(1, &t.fbo2);
        GLuint tx[4] = {t.color, t.attr, t.depth, t.out};
        glDeleteTextures(4, tx);
    }
    t.scale = scale;
    auto tex = [&](GLuint& name, GLenum fmt) {
        glCreateTextures(GL_TEXTURE_2D, 1, &name);
        glTextureStorage2D(name, 1, fmt, 256 * scale, 192 * scale);
        glTextureParameteri(name, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(name, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    };
    tex(t.color, GL_RGBA8);
    tex(t.attr, GL_RGBA8);
    tex(t.depth, GL_DEPTH32F_STENCIL8);
    tex(t.out, GL_RGBA8);
    glCreateFramebuffers(1, &t.fbo);
    glNamedFramebufferTexture(t.fbo, GL_COLOR_ATTACHMENT0, t.color, 0);
    glNamedFramebufferTexture(t.fbo, GL_COLOR_ATTACHMENT1, t.attr, 0);
    glNamedFramebufferTexture(t.fbo, GL_DEPTH_STENCIL_ATTACHMENT, t.depth, 0);
    GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glNamedFramebufferDrawBuffers(t.fbo, 2, bufs);
    glCreateFramebuffers(1, &t.fbo2);
    glNamedFramebufferTexture(t.fbo2, GL_COLOR_ATTACHMENT0, t.out, 0);
    if (glCheckNamedFramebufferStatus(t.fbo, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE ||
        glCheckNamedFramebufferStatus(t.fbo2, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        nds_note("render: the 3D target at scale %d is not complete", scale);
}

static float zdepth(int32_t z, int32_t w) { return w ? (float)((double)z / w * 0.5 + 0.5) : 0.5f; }

static void draw_polys(const Render3dJob& J, GlTarget& T);

GLuint render_draw(const Render3dJob& J, GlTarget& T) {
    glBindFramebuffer(GL_FRAMEBUFFER, T.fbo);
    glViewport(0, 0, 256 * T.scale, 192 * T.scale);
    uint32_t cc = J.clear_color;
    auto c5 = [](uint32_t c) { return c == 0 ? 0.0f : (float)(c * 2 + 1) / 63.0f; };
    float col[4] = {c5(cc & 31), c5(cc >> 5 & 31), c5(cc >> 10 & 31), (float)(cc >> 16 & 31) / 31.0f};
    float fog[4] = {(cc & 0x8000) ? 1.0f : 0.0f, (float)(cc >> 24 & 63) / 63.0f, 0, 1};
    double z24 = J.clear_depth * 512.0 + 511.0;
    float depth = (float)(J.wbuffer ? z24 / 16777215.0 : ((z24 / 512.0 - 0x3FFF) / 16384.0) * 0.5 + 0.5);
    glDepthMask(GL_TRUE);
    glClearNamedFramebufferfv(T.fbo, GL_COLOR, 0, col);
    glClearNamedFramebufferfv(T.fbo, GL_COLOR, 1, fog);
    glClearNamedFramebufferfv(T.fbo, GL_DEPTH, 0, &depth);
    if (J.valid && !J.polys.empty()) draw_polys(J, T);
    if (!(J.disp3dcnt & 0xA0)) return T.color;

    glBindFramebuffer(GL_FRAMEBUFFER, T.fbo2);
    glUseProgram(fog_prog);
    glProgramUniform1ui(fog_prog, fl_disp, J.disp3dcnt);
    glProgramUniform1ui(fog_prog, fl_wbuf, J.wbuffer ? 1u : 0u);
    glProgramUniform1ui(fog_prog, fl_col, J.fog_color);
    glProgramUniform1ui(fog_prog, fl_off, J.fog_offset & 0x7FFF);
    uint32_t table[32];
    for (int i = 0; i < 32; ++i) table[i] = J.fog_table[i] & 0x7F;
    glProgramUniform1uiv(fog_prog, fl_table, 32, table);
    uint32_t edge[8];
    for (int i = 0; i < 8; ++i) edge[i] = J.edge[i];
    glProgramUniform1uiv(fog_prog, fl_edge, 8, edge);
    glProgramUniform1ui(fog_prog, fl_id, cc >> 24 & 63);
    glProgramUniform1f(fog_prog, fl_depth, depth);
    glProgramUniform1i(fog_prog, fl_scale, T.scale);
    glBindTextureUnit(0, T.color);
    glBindTextureUnit(1, T.attr);
    glBindTextureUnit(2, T.depth);
    glBindVertexArray(empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glUseProgram(0);
    return T.out;
}

static void draw_polys(const Render3dJob& J, GlTarget& T) {
    if (getenv("NDSKIT_POLYS")) {
        for (const GxPoly& p : J.polys) {
            std::fprintf(stderr, "poly attr %08X tex %08X pal %04X:", p.attr, p.tex, p.pal);
            for (uint32_t i = 0; i < p.n; ++i) {
                const GxVertex& g = J.verts[p.first + i];
                std::fprintf(stderr, " (%d,%d %.3f,%.3f st %.3f,%.3f w %d)", g.ix, g.iy, g.sx, g.sy, g.s, g.t, g.w);
            }
            std::fprintf(stderr, "\n");
        }
    }
    // the vertices, in drawing order; runs of the same state are one draw each
    static std::vector<Vtx> vs;
    // kind: 0 opaque, 1 translucent, 2 translucent + depth, 3 lines, 4 shadow mask (ID 0),
    // 5 shadow (ID 1-63), 6 shadow + depth, 7 the opaque pixels of a translucent polygon of alpha 31
    struct Run { GLint first; GLsizei n; int kind, id; bool eq; };
    static std::vector<Run> runs;
    vs.clear();
    runs.clear();
    const bool snap = T.scale == 1, marks_edges = (J.disp3dcnt & 0x20) != 0;
    for (const GxPoly& p : J.polys) {
        if (p.n < 3 || p.n > 10) continue;          // (never: a quad clipped by six planes)
        uint32_t mode = p.attr >> 4 & 3, alpha = p.attr >> 16 & 31, part = 0;
        int kind = alpha == 0 ? 3 : !p.translucent ? 0 : (p.attr & 0x800) ? 2 : 1;
        if (mode == 3 && alpha) kind = (p.attr >> 24 & 63) == 0 ? 4 : (p.attr & 0x800) ? 6 : 5;
        const bool split = (kind == 1 || kind == 2) && alpha == 31, eq = (p.attr & 0x4000) != 0;
        const int id = kind == 4 ? -1 : (int)(p.attr >> 24 & 63);
        GLint first = (GLint)vs.size();
        auto put = [&](const GxVertex& g, const float* side) {
            Vtx v;
            v.pos[0] = snap ? (float)g.ix : g.sx;
            v.pos[1] = snap ? (float)g.iy : g.sy;
            v.pos[2] = zdepth(g.z, g.w);
            v.pos[3] = std::max(g.w, 1) / 4096.0f;
            v.col[0] = g.r; v.col[1] = g.g; v.col[2] = g.b;
            v.tc[0] = g.s; v.tc[1] = g.t;
            v.wraw = (float)g.w;
            if (eq) equal_depth(v.pos[2], v.wraw);
            v.poly[0] = p.attr; v.poly[1] = p.tex; v.poly[2] = p.pal; v.poly[3] = part;
            for (int k = 0; k < kEdgeSides; ++k) v.side[k] = side ? side[k] : 0.0f;
            vs.push_back(v);
        };
        const GxVertex* g = &J.verts[p.first];
        float px[10], py[10];
        for (uint32_t i = 0; i < p.n; ++i) { px[i] = snap ? (float)g[i].ix : g[i].sx; py[i] = snap ? (float)g[i].iy : g[i].sy; }
        auto fan = [&] {
            for (uint32_t i = 1; i + 1 < p.n; ++i) {
                float d[3][kEdgeSides] = {};
                if (marks_edges) edge_distances(px, py, (int)p.n, (int)i, d);
                put(g[0], d[0]); put(g[i], d[1]); put(g[i + 1], d[2]);
            }
        };
        if (split) {
            part = 1;
            fan();
            runs.push_back({first, (GLsizei)vs.size() - first, 7, id, eq});
            first = (GLint)vs.size();
            part = 2;
        }
        if (kind == 3) {
            for (uint32_t i = 0; i < p.n; ++i) { put(g[i], nullptr); put(g[(i + 1) % p.n], nullptr); }
        } else fan();
        GLsizei n = (GLsizei)vs.size() - first;
        // (a shadow goes polygon by polygon: the next one of its ID finds this one's, and does not blend over it)
        const bool alone = kind == 5 || kind == 6 || split;
        if (!runs.empty() && !alone && runs.back().kind == kind && runs.back().eq == eq && runs.back().id == id) runs.back().n += n;
        else runs.push_back({first, n, kind, id, eq});
    }
    size_t bytes = vs.size() * sizeof(Vtx);
    if (bytes > vbo_cap) {
        while (vbo_cap < bytes) vbo_cap *= 2;
        glNamedBufferData(vbo, (GLsizeiptr)vbo_cap, nullptr, GL_STREAM_DRAW);
    }
#ifdef __ANDROID__
    glNamedBufferData(vbo, (GLsizeiptr)vbo_cap, nullptr, GL_STREAM_DRAW);      // (a fresh one: the GPU may still read the last)
    glNamedBufferSubData(vbo, 0, (GLsizeiptr)bytes, vs.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(textex, 0, 0, 0, 1024, 512, GL_RED_INTEGER, GL_UNSIGNED_BYTE, J.tex.data());
    glTextureSubImage2D(paltex, 0, 0, 0, 256, 192, GL_RED_INTEGER, GL_UNSIGNED_SHORT, J.texpal.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
#else
    glNamedBufferSubData(vbo, 0, (GLsizeiptr)bytes, vs.data());
    glNamedBufferSubData(texbuf, 0, 0x80000, J.tex.data());
    glNamedBufferSubData(palbuf, 0, 0x18000, J.texpal.data());
#endif

    glUseProgram(prog);
    glProgramUniform1ui(prog, loc_disp, J.disp3dcnt);
    glProgramUniform1ui(prog, loc_alpharef, J.alpha_ref);
    glProgramUniform1ui(prog, loc_wbuf, J.wbuffer ? 1u : 0u);
    uint32_t toon[32];
    for (int i = 0; i < 32; ++i) toon[i] = J.toon[i];
    glProgramUniform1uiv(prog, loc_toon, 32, toon);
    glBindVertexArray(vao);
    glBindTextureUnit(0, textex);
    glBindTextureUnit(1, paltex);
    glEnable(GL_DEPTH_TEST);
    // The stencil: the ID of the polygon last drawn at the pixel (bits 0-5), whether that was a translucent one
    // (bit 6), the mark a shadow's mask leaves (bit 7).
    auto stencil = [](GLenum func, int ref, GLuint look, GLuint write, GLenum zfail, GLenum pass) {
        glStencilFunc(func, ref, look);
        glStencilMask(write);
        glStencilOp(GL_KEEP, zfail, pass);
    };
    auto colours = [](GLboolean on) {
#ifdef __ANDROID__
        if (!g_es_indexed) { glColorMask(on, on, on, on); return; }
#endif
        glColorMaski(0, on, on, on, on);
        glColorMaski(1, on, on, on, on);
    };
    const GLint clear_id = (GLint)(J.clear_color >> 24 & 63), zero = 0;
    glStencilMask(0xFF);
    glClearNamedFramebufferiv(T.fbo, GL_STENCIL, 0, &clear_id);
    glEnable(GL_STENCIL_TEST);
    bool marks = false;
    int last = -1;
    for (const Run& r : runs) {
        glDepthFunc(r.eq ? GL_LEQUAL : GL_LESS);
        if (r.kind == 4) {
            // a shadow's mask: marked where it fails the depth test, nothing drawn; after shadows, from no marks
            if (marks && last != 4) {
                glStencilMask(0x80);
                glClearNamedFramebufferiv(T.fbo, GL_STENCIL, 0, &zero);
            }
            marks = true;
            last = 4;
            stencil(GL_ALWAYS, 0x80, 0xFF, 0x80, GL_REPLACE, GL_KEEP);
            glDepthMask(GL_FALSE);
            colours(GL_FALSE);
            glDrawArrays(GL_TRIANGLES, r.first, r.n);
            colours(GL_TRUE);
            continue;
        }
        const bool shadow = r.kind == 5 || r.kind == 6;
        if (shadow) {
            // the marks taken from the pixels of its own ID, then the shadow where marks are left
            stencil(GL_EQUAL, r.id, 0x3F, 0x80, GL_KEEP, GL_ZERO);
            glDepthMask(GL_FALSE);
            colours(GL_FALSE);
            glDrawArrays(GL_TRIANGLES, r.first, r.n);
            colours(GL_TRUE);
            stencil(GL_EQUAL, 0xC0 | r.id, 0x80, 0x7F, GL_KEEP, GL_REPLACE);
        } else if (r.kind == 0 || r.kind == 3 || r.kind == 7) {
            stencil(GL_ALWAYS, r.id, 0xFF, 0x7F, GL_KEEP, GL_REPLACE);
        } else {
            stencil(GL_NOTEQUAL, 0x40 | r.id, 0x7F, 0x7F, GL_KEEP, GL_REPLACE);
        }
        last = r.kind;
        // (under a translucent pixel the opaque polygon's ID and side stay)
        const GLboolean own = r.kind == 0 || r.kind == 3 || r.kind == 7;
#ifdef __ANDROID__
        if (!g_es_indexed && !own) {
            // one target at a time: first the fog flag, touching neither stencil nor depth, then the colour
            static const GLenum to_attr[2] = {GL_NONE, GL_COLOR_ATTACHMENT1}, to_color[2] = {GL_COLOR_ATTACHMENT0, GL_NONE}, both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
            const bool mix = J.disp3dcnt & 8;
            glDrawBuffers(2, to_attr);
            glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
            glStencilMask(0);
            glDepthMask(GL_FALSE);
            if (mix) { glEnable(GL_BLEND); glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ONE); glBlendEquationSeparate(GL_MIN, GL_MIN); }
            glDrawArrays(GL_TRIANGLES, r.first, r.n);
            glDrawBuffers(2, to_color);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glStencilMask(0x7F);
            glDepthMask(r.kind == 1 || r.kind == 5 ? GL_FALSE : GL_TRUE);
            if (mix) { glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE); glBlendEquationSeparate(GL_FUNC_ADD, GL_MAX); }
            glDrawArrays(GL_TRIANGLES, r.first, r.n);
            glDisable(GL_BLEND);
            glDrawBuffers(2, both);
            continue;
        }
        if (!g_es_indexed) {
            glDepthMask(GL_TRUE);
            glDrawArrays(r.kind == 3 ? GL_LINES : GL_TRIANGLES, r.first, r.n);
            continue;
        }
#endif
        glColorMaski(1, GL_TRUE, own, own, own);
        bool blend = (r.kind == 1 || r.kind == 2 || r.kind == 5 || r.kind == 6) && (J.disp3dcnt & 8);
        if (blend) {
            // the colour blended, its alpha the greater; the fog flag kept only where both have it
            glEnablei(GL_BLEND, 0);
            glBlendFuncSeparatei(0, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE);
            glBlendEquationSeparatei(0, GL_FUNC_ADD, GL_MAX);
            glEnablei(GL_BLEND, 1);
            glBlendFuncSeparatei(1, GL_ONE, GL_ONE, GL_ONE, GL_ONE);
            glBlendEquationSeparatei(1, GL_MIN, GL_MIN);
        } else {
            glDisablei(GL_BLEND, 0);
            glDisablei(GL_BLEND, 1);
        }
        glDepthMask(r.kind == 1 || r.kind == 5 ? GL_FALSE : GL_TRUE);
        glDrawArrays(r.kind == 3 ? GL_LINES : GL_TRIANGLES, r.first, r.n);
    }
#ifdef __ANDROID__
    if (g_es_indexed)
#endif
    {
        glDisablei(GL_BLEND, 0);
        glDisablei(GL_BLEND, 1);
        glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glUseProgram(0);
}
