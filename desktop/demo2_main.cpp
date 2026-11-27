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
static float smooth01(float x){ x = x < 0 ? 0 : (x > 1 ? 1 : x); return x * x * (3 - 2 * x); }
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
    std::string outDir = ".";
    int N = 560;
    if (argc > 1) outDir = argv[1];
    if (argc > 2) N = atoi(argv[2]);
    if (argc > 3) { W = atoi(argv[3]); H = atoi(argv[4]); }
    mkdir(outDir.c_str(), 0755);
    if (!initEgl(W, H)) return 1;
    static Game game;
    static Renderer renderer;
    std::string err;
    if (!renderer.init(&err)) { printf("init failed:\n%s\n", err.c_str()); return 1; }
    game.init(W, H, outDir.c_str(), false);   // fresh save dir: no world yet -> menu + "no save" hint
    game.freeCam = false;
    game.screen_ = SC_MENU;

    int fy = 0; (void)fy;
    const Btn* cont = nullptr;
    for (const Btn& b : game.buttons()) if (b.id == BTN_CONTINUE) cont = &b;
    float cxb = cont ? (cont->x + cont->w * 0.5f) / W : 0.5f;
    float cyb = cont ? (cont->y + cont->h * 0.5f) / H : 0.45f;

    float t = 0;
    const Btn* mb = nullptr; const Btn* pb = nullptr; const Btn* st = nullptr;
    float mx = 0.9f, my = 0.7f;
    for (int f = 0; f < N; ++f) {
        InputFrame in; in.width = W; in.height = H;
        auto ev = [&](int type, int id, float x, float y) { TouchEvent e; e.type = type; e.id = id; e.x = x; e.y = y; in.touches.push_back(e); };

        if (f == 78) { ev(0, 1, cxb, cyb); }
        if (f == 84) { ev(2, 1, cxb, cyb);
            // tapping 继续游戏 enters the world; grab the in-game buttons now that layout() ran
            for (const Btn& b : game.buttons()) {
                if (b.id == BTN_MINE) mb = &b;
                if (b.id == BTN_PLACE) pb = &b;
                if (b.id == BTN_SET) st = &b;
            }
            if (mb) { mx = (mb->x + mb->w * 0.5f) / W; my = (mb->y + mb->h * 0.5f) / H; }
        }

        if (f == 90) {
            // stand on the plaza edge, terraces and sky in one frame
            game.camPos = v3(28.5f, (float)game.world.topAt(28, 29) + 1.0f, 29.5f);
            game.setLook(-0.05f, -0.50f);
        }
        // 1.5-3.0 s: hold 挖 on the terrace wall - shards fly, then the same thumb slides
        if (f == 112) ev(0, 2, mx, my);
        if (f > 130 && f <= 170) { float u = (f - 130) / 40.0f; ev(1, 2, mx - 0.045f * u, my + 0.030f * u); }
        if (f == 171) ev(1, 2, mx, my);
        if (f == 186) ev(2, 2, mx, my);
        // 3.1-5.0 s: slow pan around - Neptune leaves, Saturn and its rings, then the huge sun
        if (f > 190 && f <= 300) {
            float u = smooth01((f - 190) / 110.0f);
            game.setLook(-0.05f + 3.95f * u, -0.50f + 0.44f * u);
        }
        // 5.0-5.8 s: straight down at the regolith, the horizon stays level
        if (f > 305 && f <= 340) {
            float u = smooth01((f - 305) / 35.0f);
            game.setLook(3.90f, -0.06f - 1.05f * u);
        }
        // 5.8-6.4 s: back up to eye level
        if (f > 345 && f <= 380) {
            float u = smooth01((f - 345) / 35.0f);
            game.setLook(3.90f, -1.11f + 0.81f * u);
        }
        // 6.4-7.4 s: walk with the stick, brushing two blocks - no auto hop
        if (f == 386) ev(0, 7, 0.186f, 0.814f);
        if (f == 387) ev(1, 7, 0.186f, 0.814f);
        if (f > 387 && f <= 440) { float u = (f - 387) / 53.0f; ev(1, 7, 0.186f, 0.814f - 0.105f * u); }
        if (f == 441) ev(2, 7, 0.186f, 0.709f);

        game.update(in, 1.0f / 60.0f);
        t += 1.0f / 60.0f;
        game.render(renderer, t);
        char buf[512];
        snprintf(buf, sizeof(buf), "%s/f_%03d.png", outDir.c_str(), f);
        grab(buf);
        if (f % 20 == 0)
            printf("f%3d screen=%d yaw=%.2f pitch=%.2f aim=%d(%d,%d,%d) parts=%d mp=%.2f\n",
                   f, (int)game.screen_, game.yaw, game.pitch, (int)game.aim.hit, game.aim.x, game.aim.y, game.aim.z,
                   (int)game.parts_.size(), game.mineProgress_);
        fflush(stdout);
    }
    printf("done %d frames\n", N);
    return 0;
}
