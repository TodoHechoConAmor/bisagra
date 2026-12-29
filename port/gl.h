// The OpenGL 4.5 calls the renderer uses, on OpenGL 4.1 (all that macOS has): what 4.1 lacks
// (direct state access) is done here by binding.
#pragma once
#ifdef _WIN32
#include "win/gl_win.h"
#elif defined(__ANDROID__)
#include "android/gl_es.h"
#else
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#endif
#include <cstdint>
#include <unordered_map>
inline std::unordered_map<GLuint, GLenum> g_tex_target;
inline void glCreateTextures(GLenum t, GLsizei n, GLuint* p) { glGenTextures(n, p); for (int i = 0; i < n; ++i) { g_tex_target[p[i]] = t; glBindTexture(t, p[i]); } }
inline void tex_bind(GLuint t) { glBindTexture(g_tex_target[t], t); }
inline void glBindTextureUnit(GLuint u, GLuint t) { glActiveTexture(GL_TEXTURE0 + u); tex_bind(t); }
inline void glTextureParameteri(GLuint t, GLenum k, GLint v) { tex_bind(t); glTexParameteri(g_tex_target[t], k, v); }
inline void glTextureStorage2D(GLuint t, GLsizei, GLenum f, GLsizei w, GLsizei h) {
    tex_bind(t);
    GLenum ef = GL_RGBA, ty = GL_UNSIGNED_BYTE;
    if (f == GL_RG32UI) { ef = GL_RG_INTEGER; ty = GL_UNSIGNED_INT; }
    if (f == GL_DEPTH32F_STENCIL8) { ef = GL_DEPTH_STENCIL; ty = GL_FLOAT_32_UNSIGNED_INT_24_8_REV; }
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)f, w, h, 0, ef, ty, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
}
inline void glTextureSubImage2D(GLuint t, GLint l, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void* p) { tex_bind(t); glTexSubImage2D(GL_TEXTURE_2D, l, x, y, w, h, f, ty, p); }
inline void glGetTextureImage(GLuint t, GLint l, GLenum f, GLenum ty, GLsizei, void* p) { tex_bind(t); glPixelStorei(GL_PACK_ALIGNMENT, 1); glGetTexImage(GL_TEXTURE_2D, l, f, ty, p); }
#ifndef __ANDROID__
inline void glTextureBuffer(GLuint t, GLenum f, GLuint b) { tex_bind(t); glTexBuffer(GL_TEXTURE_BUFFER, f, b); }
#endif
inline void glCreateBuffers(GLsizei n, GLuint* p) { glGenBuffers(n, p); }
inline void glNamedBufferData(GLuint b, GLsizeiptr n, const void* p, GLenum u) { glBindBuffer(GL_ARRAY_BUFFER, b); glBufferData(GL_ARRAY_BUFFER, n, p, u); }
inline void glNamedBufferSubData(GLuint b, GLintptr o, GLsizeiptr n, const void* p) { glBindBuffer(GL_ARRAY_BUFFER, b); glBufferSubData(GL_ARRAY_BUFFER, o, n, p); }
inline void glCreateVertexArrays(GLsizei n, GLuint* p) { glGenVertexArrays(n, p); }
inline GLuint g_va_buf; inline GLsizei g_va_stride;
inline void glVertexArrayVertexBuffer(GLuint, GLuint, GLuint b, GLintptr, GLsizei s) { g_va_buf = b; g_va_stride = s; }
inline void glEnableVertexArrayAttrib(GLuint v, GLuint i) { glBindVertexArray(v); glEnableVertexAttribArray(i); }
inline void glVertexArrayAttribFormat(GLuint v, GLuint i, GLint n, GLenum t, GLboolean k, GLuint o) { glBindVertexArray(v); glBindBuffer(GL_ARRAY_BUFFER, g_va_buf); glVertexAttribPointer(i, n, t, k, g_va_stride, (void*)(uintptr_t)o); }
inline void glVertexArrayAttribIFormat(GLuint v, GLuint i, GLint n, GLenum t, GLuint o) { glBindVertexArray(v); glBindBuffer(GL_ARRAY_BUFFER, g_va_buf); glVertexAttribIPointer(i, n, t, g_va_stride, (void*)(uintptr_t)o); }
inline void glVertexArrayAttribBinding(GLuint, GLuint, GLuint) {}
inline void glCreateFramebuffers(GLsizei n, GLuint* p) { glGenFramebuffers(n, p); }
inline void glNamedFramebufferTexture(GLuint f, GLenum a, GLuint t, GLint l) { glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture(GL_FRAMEBUFFER, a, t, l); }
inline void glNamedFramebufferDrawBuffers(GLuint f, GLsizei n, const GLenum* b) { glBindFramebuffer(GL_FRAMEBUFFER, f); glDrawBuffers(n, b); }
inline GLenum glCheckNamedFramebufferStatus(GLuint f, GLenum) { glBindFramebuffer(GL_FRAMEBUFFER, f); return glCheckFramebufferStatus(GL_FRAMEBUFFER); }
inline void glClearNamedFramebufferfv(GLuint f, GLenum b, GLint i, const GLfloat* v) { glBindFramebuffer(GL_FRAMEBUFFER, f); glClearBufferfv(b, i, v); }
inline void glClearNamedFramebufferiv(GLuint f, GLenum b, GLint i, const GLint* v) { glBindFramebuffer(GL_FRAMEBUFFER, f); glClearBufferiv(b, i, v); }

GLuint gl_program(const char* vs, const char* fs);
struct Render3dJob;
struct GlTarget { GLuint fbo = 0, color = 0, attr = 0, depth = 0, fbo2 = 0, out = 0; int scale = 0; };
bool render_init();
void render_target(GlTarget& t, int scale);
GLuint render_draw(const Render3dJob& job, GlTarget& t);
