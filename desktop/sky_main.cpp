// demo_main.cpp — desktop capture of a *played* session (real touch events), for the feel video.
#include "game.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <zlib.h>
#include <sys/stat.h>
#include <string>
#include <cstring>
#include <vector>
#include <cmath>

static void put32(std::vector<uint8_t>& b, uint32_t v) { b.push_back((v >> 24) & 0xff); b.push_back((v >> 16) & 0xff); b.push_back((v >> 8) & 0xff); b.push_back(v & 0xff); }
static void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
    put32(out, (uint32_t)data.size());
    std::vector<uint8_t> td;
    for (int i = 0; i < 4; ++i) td.push_back((uint8_t)type[i]);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    uint32_t crc = (uint32_t)crc32(0L, td.data(), (uInt)td.size());
    put32(out, crc);
}
static bool writePng(const std::string& path, const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<uint8_t> raw;
    raw.reserve((size_t)(w * 4 + 1) * h);
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        const uint8_t* row = &rgba[(size_t)y * w * 4];
        raw.insert(raw.end(), row, row + w * 4);
    }
    uLongf clen = compressBound((uLong)raw.size());
    std::vector<uint8_t> comp(clen);
    if (compress2(comp.data(), &clen, raw.data(), (uLong)raw.size(), 6) != Z_OK) return false;
    comp.resize(clen);
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    std::vector<uint8_t> ihdr;
    put32(ihdr, (uint32_t)w); put32(ihdr, (uint32_t)h);
    ihdr.push_back(8); ihdr.push_back(6); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
    chunk(out, "IHDR", ihdr);
    chunk(out, "IDAT", comp);
    chunk(out, "IEND", {});
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    return true;
}

static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static EGLContext g_ctx = EGL_NO_CONTEXT;
static EGLSurface g_surf = EGL_NO_SURFACE;
static int g_w = 1280, g_h = 720;
static GLuint g_fbo = 0, g_color = 0, g_depth = 0;

static bool initEgl(int w, int h) {
    g_w = w; g_h = h;
    g_dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (g_dpy == EGL_NO_DISPLAY) { printf("no egl display\n"); return false; }
    eglInitialize(g_dpy, NULL, NULL);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
                   EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg; EGLint n = 0;
    eglChooseConfig(g_dpy, ca, &cfg, 1, &n);
    if (!n) { printf("no egl config\n"); return false; }
    EGLint pb[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
    g_surf = eglCreatePbufferSurface(g_dpy, cfg, pb);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ctxa[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
    g_ctx = eglCreateContext(g_dpy, cfg, EGL_NO_CONTEXT, ctxa);
    if (g_ctx == EGL_NO_CONTEXT) { printf("no ctx\n"); return false; }
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) { printf("makecurrent fail\n"); return false; }
    glGenTextures(1, &g_color);
    glBindTexture(GL_TEXTURE_2D, g_color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenRenderbuffers(1, &g_depth);
    glBindRenderbuffer(GL_RENDERBUFFER, g_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &g_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { printf("fbo incomplete\n"); return false; }
    return true;
}

static void grab(const std::string& path) {
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFinish();
    std::vector<uint8_t> pix((size_t)g_w * g_h * 4);
    glReadPixels(0, 0, g_w, g_h, GL_RGBA, GL_UNSIGNED_BYTE, pix.data());
    std::vector<uint8_t> flip((size_t)g_w * g_h * 4);
    for (int y = 0; y < g_h; ++y) memcpy(&flip[(size_t)y * g_w * 4], &pix[(size_t)(g_h - 1 - y) * g_w * 4], (size_t)g_w * 4);
    writePng(path, flip, g_w, g_h);
}



int main(int argc, char** argv) {
    int W = 1280, H = 720;
    std::string outDir = argc > 1 ? argv[1] : ".";
    int N = argc > 2 ? atoi(argv[2]) : 8;
    mkdir(outDir.c_str(), 0755);
    if (!initEgl(W, H)) return 1;
    static Game game;
    static Renderer renderer;
    std::string err;
    if (!renderer.init(&err)) { printf("init failed:\n%s\n", err.c_str()); return 1; }
    game.init(W, H, outDir.c_str(), true);
    game.freeCam = true;
    game.screen_ = SC_PLAY;
    game.hideHud = true;
    game.camPos = v3(32, 40, 32);
    InputFrame empty; empty.width = W; empty.height = H;
    for (int i = 0; i < N; ++i) {
        game.yaw = 6.2831853f * i / N;
        game.pitch = -0.06f;
        game.settingsOpen_ = false;
        game.update(empty, 1.0f / 60.0f);
        game.render(renderer, 1.0f);
        char buf[512];
        snprintf(buf, sizeof(buf), "%s/sky_%02d.png", outDir.c_str(), i);
        grab(buf);
    }
    printf("done %d\n", N);
    return 0;
}
