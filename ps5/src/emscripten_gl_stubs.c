/* Clean stubs for emscripten_gl* and emscripten_webgl_* (SDL3 uses software renderer). */
#include "claw_host.h"

u32 w2c_env_emscripten_webgl_create_context(struct w2c_env* env, u32 t, u32 a) { (void)env;(void)t;(void)a; return 0; }
u32 w2c_env_emscripten_webgl_destroy_context(struct w2c_env* env, u32 c) { (void)env;(void)c; return 0; }
u32 w2c_env_emscripten_webgl_make_context_current(struct w2c_env* env, u32 c) { (void)env;(void)c; return 0; }

void w2c_env_emscripten_glActiveTexture(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glAttachShader(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBeginQueryEXT(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBindAttribLocation(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glBindBuffer(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBindFramebuffer(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBindRenderbuffer(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBindTexture(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBindVertexArrayOES(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glBlendColor(struct w2c_env* p0, f32 p1, f32 p2, f32 p3, f32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glBlendEquation(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glBlendEquationSeparate(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBlendFunc(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glBlendFuncSeparate(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glBufferData(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glBufferSubData(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
u32 w2c_env_emscripten_glCheckFramebufferStatus(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
void w2c_env_emscripten_glClear(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glClearColor(struct w2c_env* p0, f32 p1, f32 p2, f32 p3, f32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glClearDepthf(struct w2c_env* p0, f32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glClearStencil(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glClipControlEXT(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glColorMask(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glCompileShader(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glCompressedTexImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; }
void w2c_env_emscripten_glCompressedTexSubImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8, u32 p9) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; (void)p9; }
void w2c_env_emscripten_glCopyTexImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; }
void w2c_env_emscripten_glCopyTexSubImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; }
u32 w2c_env_emscripten_glCreateProgram(struct w2c_env* p0) { (void)p0; return 0; }
u32 w2c_env_emscripten_glCreateShader(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
void w2c_env_emscripten_glCullFace(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDeleteBuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDeleteFramebuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDeleteProgram(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDeleteQueriesEXT(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDeleteRenderbuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDeleteShader(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDeleteTextures(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDeleteVertexArraysOES(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDepthFunc(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDepthMask(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDepthRangef(struct w2c_env* p0, f32 p1, f32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDetachShader(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDisable(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDisableVertexAttribArray(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glDrawArrays(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glDrawArraysInstancedANGLE(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glDrawBuffersWEBGL(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glDrawElements(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glDrawElementsInstancedANGLE(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glEnable(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glEnableVertexAttribArray(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glEndQueryEXT(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glFinish(struct w2c_env* p0) { (void)p0; }
void w2c_env_emscripten_glFlush(struct w2c_env* p0) { (void)p0; }
void w2c_env_emscripten_glFramebufferRenderbuffer(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glFramebufferTexture2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glFrontFace(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glGenBuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenFramebuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenQueriesEXT(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenRenderbuffers(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenTextures(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenVertexArraysOES(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGenerateMipmap(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glGetActiveAttrib(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; }
void w2c_env_emscripten_glGetActiveUniform(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; }
void w2c_env_emscripten_glGetAttachedShaders(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
u32 w2c_env_emscripten_glGetAttribLocation(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; return 0; }
void w2c_env_emscripten_glGetBooleanv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGetBufferParameteriv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
u32 w2c_env_emscripten_glGetError(struct w2c_env* p0) { (void)p0; return 0; }
void w2c_env_emscripten_glGetFloatv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGetFramebufferAttachmentParameteriv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glGetIntegerv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glGetProgramInfoLog(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glGetProgramiv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetQueryObjecti64vEXT(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetQueryObjectivEXT(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetQueryObjectui64vEXT(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetQueryObjectuivEXT(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetQueryivEXT(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetRenderbufferParameteriv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetShaderInfoLog(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glGetShaderPrecisionFormat(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glGetShaderSource(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glGetShaderiv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
u32 w2c_env_emscripten_glGetString(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
void w2c_env_emscripten_glGetTexParameterfv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetTexParameteriv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
u32 w2c_env_emscripten_glGetUniformLocation(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; return 0; }
void w2c_env_emscripten_glGetUniformfv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetUniformiv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetVertexAttribPointerv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetVertexAttribfv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glGetVertexAttribiv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glHint(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
u32 w2c_env_emscripten_glIsBuffer(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsEnabled(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsFramebuffer(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsProgram(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsQueryEXT(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsRenderbuffer(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsShader(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsTexture(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
u32 w2c_env_emscripten_glIsVertexArrayOES(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; return 0; }
void w2c_env_emscripten_glLineWidth(struct w2c_env* p0, f32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glLinkProgram(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glPixelStorei(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glPolygonModeWEBGL(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glPolygonOffset(struct w2c_env* p0, f32 p1, f32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glPolygonOffsetClampEXT(struct w2c_env* p0, f32 p1, f32 p2, f32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glQueryCounterEXT(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glReadPixels(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; }
void w2c_env_emscripten_glReleaseShaderCompiler(struct w2c_env* p0) { (void)p0; }
void w2c_env_emscripten_glRenderbufferStorage(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glSampleCoverage(struct w2c_env* p0, f32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glScissor(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glShaderBinary(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glShaderSource(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glStencilFunc(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glStencilFuncSeparate(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glStencilMask(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glStencilMaskSeparate(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glStencilOp(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glStencilOpSeparate(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glTexImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8, u32 p9) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; (void)p9; }
void w2c_env_emscripten_glTexParameterf(struct w2c_env* p0, u32 p1, u32 p2, f32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glTexParameterfv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glTexParameteri(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glTexParameteriv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glTexSubImage2D(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6, u32 p7, u32 p8, u32 p9) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; (void)p7; (void)p8; (void)p9; }
void w2c_env_emscripten_glUniform1f(struct w2c_env* p0, u32 p1, f32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glUniform1fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform1i(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glUniform1iv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform2f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform2fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform2i(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform2iv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform3f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3, f32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glUniform3fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform3i(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glUniform3iv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform4f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3, f32 p4, f32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glUniform4fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniform4i(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glUniform4iv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glUniformMatrix2fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glUniformMatrix3fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glUniformMatrix4fv(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glUseProgram(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glValidateProgram(struct w2c_env* p0, u32 p1) { (void)p0; (void)p1; }
void w2c_env_emscripten_glVertexAttrib1f(struct w2c_env* p0, u32 p1, f32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttrib1fv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttrib2f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3) { (void)p0; (void)p1; (void)p2; (void)p3; }
void w2c_env_emscripten_glVertexAttrib2fv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttrib3f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3, f32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
void w2c_env_emscripten_glVertexAttrib3fv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttrib4f(struct w2c_env* p0, u32 p1, f32 p2, f32 p3, f32 p4, f32 p5) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; }
void w2c_env_emscripten_glVertexAttrib4fv(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttribDivisorANGLE(struct w2c_env* p0, u32 p1, u32 p2) { (void)p0; (void)p1; (void)p2; }
void w2c_env_emscripten_glVertexAttribPointer(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4, u32 p5, u32 p6) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; (void)p5; (void)p6; }
void w2c_env_emscripten_glViewport(struct w2c_env* p0, u32 p1, u32 p2, u32 p3, u32 p4) { (void)p0; (void)p1; (void)p2; (void)p3; (void)p4; }
