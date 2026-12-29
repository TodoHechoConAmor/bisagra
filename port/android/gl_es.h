// Lo que gl.h necesita de OpenGL y OpenGL ES 3.0 (lo que tiene cualquier Android) no trae, hecho con lo que sí trae.
#pragma once
#include <GLES3/gl3.h>
#include <SDL3/SDL_video.h>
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

// La mezcla y la máscara de cada destino por separado: OpenGL ES 3.2 o una extensión. Sin ellas, render_gl.cpp dibuja en
// dos pasadas, una por destino.
inline void (*es_enablei)(GLenum, GLuint);
inline void (*es_disablei)(GLenum, GLuint);
inline void (*es_funci)(GLuint, GLenum, GLenum, GLenum, GLenum);
inline void (*es_eqi)(GLuint, GLenum, GLenum);
inline void (*es_maski)(GLuint, GLboolean, GLboolean, GLboolean, GLboolean);
inline bool g_es_indexed;
inline void es_load() {
    g_es_prog = 0;
    GLint a = 0, b = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &a); glGetIntegerv(GL_MINOR_VERSION, &b);
    const bool v32 = a > 3 || (a == 3 && b >= 2);
    const char* tail = v32 ? "" : SDL_GL_ExtensionSupported("GL_EXT_draw_buffers_indexed") ? "EXT" : SDL_GL_ExtensionSupported("GL_OES_draw_buffers_indexed") ? "OES" : nullptr;
    g_es_indexed = false;
    if (!tail || SDL_getenv("BISAGRA_SIN_INDICES")) return;
    auto get = [&](auto& f, const char* n) { f = (std::decay_t<decltype(f)>)SDL_GL_GetProcAddress((std::string(n) + tail).c_str()); return f != nullptr; };
    g_es_indexed = get(es_enablei, "glEnablei") & get(es_disablei, "glDisablei") & get(es_funci, "glBlendFuncSeparatei") & get(es_eqi, "glBlendEquationSeparatei") & get(es_maski, "glColorMaski");
}
#define glEnablei es_enablei
#define glDisablei es_disablei
#define glBlendFuncSeparatei es_funci
#define glBlendEquationSeparatei es_eqi
#define glColorMaski es_maski

// El principio de cada sombreador: el mismo texto vale para los dos, con estas diferencias.
#define GL_TEXTURE_BUFFER 0x8C2A
inline std::string es_shader(std::string s) {
    static const char* const swaps[][2] = {
        {"#version 410 core\n", "#version 300 es\n#define ES\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp usampler2D;\n"},
        {"noperspective ", ""}, {"usamplerBuffer", "usampler2D"}};
    for (auto& w : swaps) for (size_t i = 0; (i = s.find(w[0], i)) != std::string::npos; i += std::strlen(w[1])) s.replace(i, std::strlen(w[0]), w[1]);
    return s;
}
