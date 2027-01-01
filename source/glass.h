// Gercek kirilmali cam. Sahne (arka plan) once bir dokuya cizilir, yarim boyda yumusatilir;
// her cam parcasi bu dokuyu kenarlarinda bukerek ornekler. SDL'nin GLES2 cizicisiyle ayni baglam kullanilir:
// her cizimden once SDL'nin bekleyen isi bitirilir, sonra degistirilen GL durumu oldugu gibi geri konur.
#pragma once
#include <GLES2/gl2.h>
#include <SDL2/SDL.h>

#include <cstdio>

static const char *GLASS_FS =
#include "glass_fs.inc"
    ;
static const char *BLUR_FS =
#include "blur_fs.inc"
    ;
static const char *PAGE_FS =
#include "page_fs.inc"
    ;
static const char *LIQUID_FS =
#include "liquid_fs.inc"
    ;
static const char *COVER_FS =
#include "cover_fs.inc"
    ;
// aP: 0..1 birim kare. Pikselden ekrana cevrim (y asagi)
static const char *QUAD_VS =
    "attribute vec2 aP; uniform vec4 uQuad; uniform vec2 uCtr; varying vec2 vP;"
    "void main() { vec2 s = uQuad.xy + aP * uQuad.zw; vP = s - uCtr;"
    " gl_Position = vec4(s.x / 640.0 - 1.0, 1.0 - s.y / 360.0, 0.0, 1.0); }";
static const char *FULL_VS =
    "attribute vec2 aP; varying vec2 vT;"
    "void main() { vT = aP; gl_Position = vec4(aP * 2.0 - 1.0, 0.0, 1.0); }";

struct GlassGL {
    bool ok = false;
    char why[96] = "not started";  // calismazsa nedeni (X tusundaki bilgi satirinda gorunur)
    SDL_Texture *scene = nullptr;   // 1280x720: arka plan
    GLuint sceneId = 0, half[2] = {0, 0}, fbo[2] = {0, 0}, vbo = 0;
    GLuint pGlass = 0, pBlur = 0, pPage = 0, pCover = 0, pLiquid = 0;
    GLint gQuad, gCtr, gBox, gLens, gVeil, gTint, gTintB, gGlow, gOpt, bStep, pQuad, pCtr, pBox, pVeil, pOpt, cQuad, cCtr, cBox, cOpt, lPh, lCol;
};
static GlassGL g_gl;

// SDL'nin kullandigi GL durumunu saklar ve blok bitince geri koyar
struct GLKeep {
    GLint prog, tex, unit, buf, fbo, vp[4], srcRGB, dstRGB, srcA, dstA, eqRGB, eqA, at[3];
    GLboolean blend, scissor;
    GLKeep() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_BLEND_SRC_RGB, &srcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &dstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &srcA);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &dstA);
        glGetIntegerv(GL_BLEND_EQUATION_RGB, &eqRGB);
        glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &eqA);
        blend = glIsEnabled(GL_BLEND);
        scissor = glIsEnabled(GL_SCISSOR_TEST);
        for (int i = 0; i < 3; i++) glGetVertexAttribiv(i, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &at[i]);
        glDisable(GL_SCISSOR_TEST);
        glBindBuffer(GL_ARRAY_BUFFER, g_gl.vbo);
        glEnableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        glDisableVertexAttribArray(2);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    }
    ~GLKeep() {
        for (int i = 0; i < 3; i++) {
            if (at[i]) glEnableVertexAttribArray(i);
            else glDisableVertexAttribArray(i);
        }
        glBindBuffer(GL_ARRAY_BUFFER, buf);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        glBlendEquationSeparate(eqRGB, eqA);
        glBlendFuncSeparate(srcRGB, dstRGB, srcA, dstA);
        if (blend) glEnable(GL_BLEND);
        else glDisable(GL_BLEND);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        glBindTexture(GL_TEXTURE_2D, tex);
        glActiveTexture(unit);
        glUseProgram(prog);
    }
};

static GLuint glassProgram(const char *vs, const char *fs, const char *name) {
    GLuint p = glCreateProgram();
    const char *src[2] = {vs, fs};
    const GLenum kind[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
    GLint good = 1;
    for (int i = 0; i < 2 && good; i++) {
        GLuint s = glCreateShader(kind[i]);
        glShaderSource(s, 1, &src[i], nullptr);
        glCompileShader(s);
        glGetShaderiv(s, GL_COMPILE_STATUS, &good);
        if (!good) {
            char log[60] = "";
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            snprintf(g_gl.why, sizeof(g_gl.why), "%s: %s", name, log);
        }
        glAttachShader(p, s);
        glDeleteShader(s);
    }
    if (good) {
        glBindAttribLocation(p, 0, "aP");
        glLinkProgram(p);
        glGetProgramiv(p, GL_LINK_STATUS, &good);
        if (!good) snprintf(g_gl.why, sizeof(g_gl.why), "%s: link", name);
    }
    if (good) return p;
    glDeleteProgram(p);
    return 0;
}

static void glassFree() {
    if (g_gl.pGlass) glDeleteProgram(g_gl.pGlass);
    if (g_gl.pBlur) glDeleteProgram(g_gl.pBlur);
    if (g_gl.pPage) glDeleteProgram(g_gl.pPage);
    if (g_gl.pCover) glDeleteProgram(g_gl.pCover);
    if (g_gl.pLiquid) glDeleteProgram(g_gl.pLiquid);
    if (g_gl.fbo[0]) glDeleteFramebuffers(2, g_gl.fbo);
    if (g_gl.half[0]) glDeleteTextures(2, g_gl.half);
    if (g_gl.vbo) glDeleteBuffers(1, &g_gl.vbo);
    if (g_gl.scene) SDL_DestroyTexture(g_gl.scene);
    g_gl.pGlass = g_gl.pBlur = g_gl.pPage = g_gl.pCover = g_gl.pLiquid = g_gl.vbo = 0;
    g_gl.fbo[0] = g_gl.fbo[1] = g_gl.half[0] = g_gl.half[1] = 0;
    g_gl.scene = nullptr;
    g_gl.ok = false;
}

// Basarisiz olursa uygulama camsiz (eski duz gorunumle) calismaya devam eder
static void glassInit(SDL_Renderer *r) {
    SDL_RendererInfo inf;
    if (SDL_GetRendererInfo(r, &inf) != 0 || !inf.name || SDL_strcmp(inf.name, "opengles2") != 0) {
        snprintf(g_gl.why, sizeof(g_gl.why), "renderer: %s", inf.name ? inf.name : "?");
        return;
    }
    g_gl.scene = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, 1280, 720);
    if (!g_gl.scene) {
        snprintf(g_gl.why, sizeof(g_gl.why), "scene: %s", SDL_GetError());
        return;
    }
    SDL_SetTextureScaleMode(g_gl.scene, SDL_ScaleModeLinear);
    SDL_SetTextureBlendMode(g_gl.scene, SDL_BLENDMODE_NONE);
    SDL_RenderFlush(r);
    float tw, th;
    if (SDL_GL_BindTexture(g_gl.scene, &tw, &th) != 0) {
        snprintf(g_gl.why, sizeof(g_gl.why), "scene bind: %s", SDL_GetError());
        glassFree();
        return;
    }
    GLint id = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &id);
    g_gl.sceneId = (GLuint)id;
    SDL_GL_UnbindTexture(g_gl.scene);
    while (glGetError() != GL_NO_ERROR) {
    }

    static const float sq[8] = {0, 0, 1, 0, 0, 1, 1, 1};
    glGenBuffers(1, &g_gl.vbo);
    bool good = true;
    {
        GLKeep keep;
        glBufferData(GL_ARRAY_BUFFER, sizeof(sq), sq, GL_STATIC_DRAW);
        glGenTextures(2, g_gl.half);
        glGenFramebuffers(2, g_gl.fbo);
        for (int i = 0; i < 2 && good; i++) {
            glBindTexture(GL_TEXTURE_2D, g_gl.half[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 640, 360, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindFramebuffer(GL_FRAMEBUFFER, g_gl.fbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_gl.half[i], 0);
            const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (st != GL_FRAMEBUFFER_COMPLETE) {
                snprintf(g_gl.why, sizeof(g_gl.why), "half size: %x", (unsigned)st);
                good = false;
            }
        }
        if (good) good = (g_gl.pGlass = glassProgram(QUAD_VS, GLASS_FS, "glass")) != 0;
        if (good) good = (g_gl.pBlur = glassProgram(FULL_VS, BLUR_FS, "blur")) != 0;
        if (good) good = (g_gl.pPage = glassProgram(QUAD_VS, PAGE_FS, "page")) != 0;
        if (good) good = (g_gl.pCover = glassProgram(QUAD_VS, COVER_FS, "cover")) != 0;
        if (good) g_gl.pLiquid = glassProgram(FULL_VS, LIQUID_FS, "liquid");  // olmazsa yalnizca sivi cizilmez
        if (good) {
            auto u = [](GLuint p, const char *n) { return glGetUniformLocation(p, n); };
            g_gl.gQuad = u(g_gl.pGlass, "uQuad");
            g_gl.gCtr = u(g_gl.pGlass, "uCtr");
            g_gl.gBox = u(g_gl.pGlass, "uBox");
            g_gl.gLens = u(g_gl.pGlass, "uLens");
            g_gl.gVeil = u(g_gl.pGlass, "uVeil");
            g_gl.gTint = u(g_gl.pGlass, "uTint");
            g_gl.gTintB = u(g_gl.pGlass, "uTintB");
            if (g_gl.pLiquid) {
                g_gl.lPh = u(g_gl.pLiquid, "uPh");
                g_gl.lCol = u(g_gl.pLiquid, "uCol");
            }
            g_gl.cQuad = u(g_gl.pCover, "uQuad");
            g_gl.cCtr = u(g_gl.pCover, "uCtr");
            g_gl.cBox = u(g_gl.pCover, "uBox");
            g_gl.cOpt = u(g_gl.pCover, "uOpt");
            g_gl.gGlow = u(g_gl.pGlass, "uGlow");
            g_gl.gOpt = u(g_gl.pGlass, "uOpt");
            g_gl.bStep = u(g_gl.pBlur, "uStep");
            g_gl.pQuad = u(g_gl.pPage, "uQuad");
            g_gl.pCtr = u(g_gl.pPage, "uCtr");
            g_gl.pBox = u(g_gl.pPage, "uBox");
            g_gl.pVeil = u(g_gl.pPage, "uVeil");
            g_gl.pOpt = u(g_gl.pPage, "uOpt");
            const GLuint ps[4] = {g_gl.pGlass, g_gl.pBlur, g_gl.pPage, g_gl.pCover};
            for (GLuint p : ps) {
                glUseProgram(p);
                glUniform1i(u(p, "uBg"), 0);
            }
        }
    }
    const GLenum er = glGetError();
    if (good && er != GL_NO_ERROR) {
        snprintf(g_gl.why, sizeof(g_gl.why), "gl %x", (unsigned)er);
        good = false;
    }
    if (!good) {
        glassFree();
        return;
    }
    g_gl.ok = true;
    if (g_gl.pLiquid) snprintf(g_gl.why, sizeof(g_gl.why), "on");  // yoksa sivinin hatasi gorunur
}

// Sahne cizimi: glassBegin() ile glassEnd() arasinda cizilen her sey camin arkasidir
static bool g_look = true;  // su an cizilen tasarim: true cam, false eski
static void glassBegin(SDL_Renderer *r) {
    if (g_look && g_gl.ok && SDL_SetRenderTarget(r, g_gl.scene) != 0) {
        snprintf(g_gl.why, sizeof(g_gl.why), "target: %s", SDL_GetError());
        g_gl.ok = false;
    }
}
// Hareketli siyah sivi: glassBegin() ile glassEnd() arasinda, zeminin ustune cizilir. t: saniye, a: gorunurluk
static void glassLiquid(SDL_Renderer *r, double t, SDL_Color c, float a) {
    if (!g_look || !g_gl.ok || !g_gl.pLiquid) return;
    SDL_RenderFlush(r);
    GLKeep keep;
    const double q = 6.283185307179586;  // acilar burada sarilir: saatlerce acik kalinca da hareket titremez
    glViewport(0, 0, 1280, 720);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_gl.pLiquid);
    glUniform4f(g_gl.lPh, (float)fmod(t * 0.17, q), (float)fmod(t * 0.13, q), (float)fmod(t * 0.21, q), (float)fmod(t * 0.022, 512.0));
    glUniform4f(g_gl.lCol, c.r / 255.f, c.g / 255.f, c.b / 255.f, a);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
static void glassEnd(SDL_Renderer *r) {
    if (!g_look || !g_gl.ok) return;
    SDL_RenderFlush(r);
    {
        GLKeep keep;
        glDisable(GL_BLEND);
        glViewport(0, 0, 640, 360);
        glUseProgram(g_gl.pBlur);
        glBindFramebuffer(GL_FRAMEBUFFER, g_gl.fbo[0]);
        glBindTexture(GL_TEXTURE_2D, g_gl.sceneId);
        glUniform2f(g_gl.bStep, 1.6f / 1280, 1.6f / 720);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindFramebuffer(GL_FRAMEBUFFER, g_gl.fbo[1]);
        glBindTexture(GL_TEXTURE_2D, g_gl.half[0]);
        glUniform2f(g_gl.bStep, 3.4f / 1280, 3.4f / 720);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    SDL_SetRenderTarget(r, nullptr);
    SDL_RenderCopy(r, g_gl.scene, nullptr, nullptr);
}

struct Glass {
    float x, y, w, h, r;
    SDL_Color tint = {255, 255, 255, 0};  // a: miktar
    SDL_Color tintB = {0, 0, 0, 0};       // grad: camin alt ucundaki renk
    bool grad = false;
    SDL_Color veil = {0, 0, 0, 0};        // tam ekran sayfanin perdesi (sayfayla ayni verilmeli)
    float glow = 0, gx = 0, gy = 0;       // basan parmagin isigi (ekran konumu)
    float a = 1.f, shadow = 0.34f, rim = 1.f, amp = 24.f, mag = 0.035f;
};
static void glassDraw(SDL_Renderer *r, const Glass &g) {
    SDL_RenderFlush(r);
    GLKeep keep;
    const float M = 36.f, cx = g.x + g.w / 2, cy = g.y + g.h / 2;
    const float mn = g.w < g.h ? g.w : g.h;
    const float rad = g.r * 2 > mn ? mn / 2 : g.r;
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, g_gl.half[1]);
    glUseProgram(g_gl.pGlass);
    glUniform4f(g_gl.gQuad, g.x - M, g.y - M, g.w + 2 * M, g.h + 2 * M);
    glUniform2f(g_gl.gCtr, cx, cy);
    glUniform4f(g_gl.gBox, cx, cy, g.w / 2, g.h / 2);
    glUniform4f(g_gl.gLens, rad, rad < 30.f ? rad : 30.f, g.amp, 0.13f);
    glUniform4f(g_gl.gVeil, g.veil.r / 255.f, g.veil.g / 255.f, g.veil.b / 255.f, g.veil.a / 255.f);
    glUniform4f(g_gl.gTint, g.tint.r / 255.f, g.tint.g / 255.f, g.tint.b / 255.f, g.tint.a / 255.f);
    const SDL_Color tb = g.grad ? g.tintB : g.tint;
    glUniform4f(g_gl.gTintB, tb.r / 255.f, tb.g / 255.f, tb.b / 255.f, tb.a / 255.f);
    glUniform4f(g_gl.gGlow, g.gx - cx, g.gy - cy, mn * 0.55f > 60.f ? mn * 0.55f : 60.f, g.glow);
    glUniform4f(g_gl.gOpt, g.a, g.shadow, g.rim, g.mag);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
// Tam ekran sayfanin zemini: bulanik sahne + perde. rad > 0: yalnizca (x,y,w,h) kutusunun yuvarlak koselerinin disi
static void glassPage(SDL_Renderer *r, SDL_Color veil, float a, float x = 0, float y = 0, float w = 1280, float h = 720, float rad = 0) {
    SDL_RenderFlush(r);
    GLKeep keep;
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, g_gl.half[1]);
    glUseProgram(g_gl.pPage);
    glUniform4f(g_gl.pQuad, x, y, w, h);
    glUniform2f(g_gl.pCtr, x + w / 2, y + h / 2);
    glUniform4f(g_gl.pBox, x + w / 2, y + h / 2, w / 2, h / 2);
    glUniform4f(g_gl.pVeil, veil.r / 255.f, veil.g / 255.f, veil.b / 255.f, veil.a / 255.f);
    glUniform3f(g_gl.pOpt, a, rad, rad > 0 ? 1.f : 0.f);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
// Album kapagi: koseleri yuvarlak, off kadar yana kaymis (sarki gecisi). Doku ABGR8888 olmali (renk sirasi cevrilmez).
static void glassCover(SDL_Renderer *r, SDL_Texture *t, float x, float y, float w, float h, float rad, float off, float a) {
    SDL_RenderFlush(r);
    float tw, th;
    if (SDL_GL_BindTexture(t, &tw, &th) != 0) return;
    GLKeep keep;  // kapak dokusu bagli kalir: keep ayni dokuyu geri baglar
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_gl.pCover);
    glUniform4f(g_gl.cQuad, x - 1, y - 1, w + 2, h + 2);
    glUniform2f(g_gl.cCtr, x + w / 2, y + h / 2);
    glUniform4f(g_gl.cBox, x + w / 2, y + h / 2, w / 2, h / 2);
    glUniform3f(g_gl.cOpt, a, rad, off);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
