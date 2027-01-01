// Lo que gl.h necesita de OpenGL y OpenGL ES 3.0 (lo que tiene cualquier Android, y el iPad) no trae, hecho con lo que sí trae.
#pragma once
#ifdef __ANDROID__
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#else
#define GLES_SILENCE_DEPRECATION
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#endif
#include <cstdint>
#include <cstring>
#include <string>
inline GLuint g_es_prog;
inline void es_use(GLuint p) { if (p != g_es_prog) { glUseProgram(p); g_es_prog = p; } }
#define glUseProgram es_use
inline void glProgramUniform1i(GLuint p, GLint l, GLint v) { es_use(p); glUniform1i(l, v); }
inline void glProgramUniform1f(GLuint p, GLint l, GLfloat v) { es_use(p); glUniform1f(l, v); }
inline void glProgramUniform1ui(GLuint p, GLint l, GLuint v) { es_use(p); glUniform1ui(l, v); }
inline void glProgramUniform1uiv(GLuint p, GLint l, GLsizei n, const GLuint* v) { es_use(p); glUniform1uiv(l, n, v); }
inline void glFramebufferTexture(GLenum t, GLenum a, GLuint x, GLint l) { glFramebufferTexture2D(t, a, GL_TEXTURE_2D, x, l); }
inline void glGetTexImage(GLenum, GLint, GLenum f, GLenum ty, void* p) {       // la textura enlazada, por un framebuffer
    GLint tex = 0, was = 0, w = 0, h = 0;
    GLuint fb;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &was);
    glGenFramebuffers(1, &fb);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, (GLuint)tex, 0);
    w = 256; h = 192;                                       // (solo se lee la imagen 3D a su tamaño de DS)
    glReadPixels(0, 0, w, h, f, ty, p);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)was);
    glDeleteFramebuffers(1, &fb);
}

// El principio de cada sombreador: el mismo texto vale para los dos, con estas diferencias.
#define GL_TEXTURE_BUFFER 0x8C2A
inline std::string es_shader(std::string s) {
    static const char* const swaps[][2] = {
        {"#version 410 core\n", "#version 300 es\n#define ES\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp usampler2D;\n"},
        {"noperspective ", ""}, {"usamplerBuffer", "usampler2D"}};
    for (auto& w : swaps) for (size_t i = 0; (i = s.find(w[0], i)) != std::string::npos; i += std::strlen(w[1])) s.replace(i, std::strlen(w[0]), w[1]);
    return s;
}
