// OpenGL en Windows: opengl32.dll solo tiene la 1.1; lo demás se pide al controlador (gl_carga, con el contexto ya creado).
#pragma once
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>
#define BIS_GL(X) \
    X(ACTIVETEXTURE, ActiveTexture) X(ATTACHSHADER, AttachShader) X(BINDBUFFER, BindBuffer) X(BINDFRAMEBUFFER, BindFramebuffer) \
    X(BINDVERTEXARRAY, BindVertexArray) X(BLENDEQUATIONSEPARATEI, BlendEquationSeparatei) X(BLENDFUNCSEPARATEI, BlendFuncSeparatei) \
    X(BUFFERDATA, BufferData) X(BUFFERSUBDATA, BufferSubData) X(CHECKFRAMEBUFFERSTATUS, CheckFramebufferStatus) \
    X(CLEARBUFFERFV, ClearBufferfv) X(CLEARBUFFERIV, ClearBufferiv) X(COLORMASKI, ColorMaski) X(COMPILESHADER, CompileShader) \
    X(CREATEPROGRAM, CreateProgram) X(CREATESHADER, CreateShader) X(DELETEFRAMEBUFFERS, DeleteFramebuffers) X(DELETESHADER, DeleteShader) \
    X(DISABLEI, Disablei) X(DRAWBUFFERS, DrawBuffers) X(ENABLEI, Enablei) X(ENABLEVERTEXATTRIBARRAY, EnableVertexAttribArray) \
    X(FRAMEBUFFERTEXTURE, FramebufferTexture) X(GENBUFFERS, GenBuffers) X(GENFRAMEBUFFERS, GenFramebuffers) X(GENVERTEXARRAYS, GenVertexArrays) \
    X(GETPROGRAMINFOLOG, GetProgramInfoLog) X(GETPROGRAMIV, GetProgramiv) X(GETSHADERINFOLOG, GetShaderInfoLog) X(GETSHADERIV, GetShaderiv) \
    X(GETUNIFORMLOCATION, GetUniformLocation) X(LINKPROGRAM, LinkProgram) X(PROGRAMUNIFORM1F, ProgramUniform1f) X(PROGRAMUNIFORM1I, ProgramUniform1i) \
    X(PROGRAMUNIFORM1UI, ProgramUniform1ui) X(PROGRAMUNIFORM1UIV, ProgramUniform1uiv) X(SHADERSOURCE, ShaderSource) X(TEXBUFFER, TexBuffer) \
    X(UNIFORM1F, Uniform1f) X(UNIFORM4FV, Uniform4fv) X(USEPROGRAM, UseProgram) X(VERTEXATTRIBIPOINTER, VertexAttribIPointer) \
    X(VERTEXATTRIBPOINTER, VertexAttribPointer)
#define X(t, n) inline PFNGL##t##PROC p_gl##n;
BIS_GL(X)
#undef X
#define glActiveTexture p_glActiveTexture
#define glAttachShader p_glAttachShader
#define glBindBuffer p_glBindBuffer
#define glBindFramebuffer p_glBindFramebuffer
#define glBindVertexArray p_glBindVertexArray
#define glBlendEquationSeparatei p_glBlendEquationSeparatei
#define glBlendFuncSeparatei p_glBlendFuncSeparatei
#define glBufferData p_glBufferData
#define glBufferSubData p_glBufferSubData
#define glCheckFramebufferStatus p_glCheckFramebufferStatus
#define glClearBufferfv p_glClearBufferfv
#define glClearBufferiv p_glClearBufferiv
#define glColorMaski p_glColorMaski
#define glCompileShader p_glCompileShader
#define glCreateProgram p_glCreateProgram
#define glCreateShader p_glCreateShader
#define glDeleteFramebuffers p_glDeleteFramebuffers
#define glDeleteShader p_glDeleteShader
#define glDisablei p_glDisablei
#define glDrawBuffers p_glDrawBuffers
#define glEnablei p_glEnablei
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glFramebufferTexture p_glFramebufferTexture
#define glGenBuffers p_glGenBuffers
#define glGenFramebuffers p_glGenFramebuffers
#define glGenVertexArrays p_glGenVertexArrays
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glGetProgramiv p_glGetProgramiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glGetShaderiv p_glGetShaderiv
#define glGetUniformLocation p_glGetUniformLocation
#define glLinkProgram p_glLinkProgram
#define glProgramUniform1f p_glProgramUniform1f
#define glProgramUniform1i p_glProgramUniform1i
#define glProgramUniform1ui p_glProgramUniform1ui
#define glProgramUniform1uiv p_glProgramUniform1uiv
#define glShaderSource p_glShaderSource
#define glTexBuffer p_glTexBuffer
#define glUniform1f p_glUniform1f
#define glUniform4fv p_glUniform4fv
#define glUseProgram p_glUseProgram
#define glVertexAttribIPointer p_glVertexAttribIPointer
#define glVertexAttribPointer p_glVertexAttribPointer
bool gl_carga();
