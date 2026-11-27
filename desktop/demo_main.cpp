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
    std::string outDir = ".";
    int N = 300;
    if (argc > 1) outDir = argv[1];
    if (argc > 2) N = atoi(argv[2]);
    if (argc > 3) { W = atoi(argv[3]); H = atoi(argv[4]); }
    mkdir(outDir.c_str(), 0755);
    if (!initEgl(W, H)) return 1;
    static Game game;
    static Renderer renderer;
    std::string err;
    if (!renderer.init(&err)) { printf("init failed:\n%s\n", err.c_str()); return 1; }
    game.init(W, H, outDir.c_str(), true);
    game.freeCam = false;
    game.screen_ = SC_PLAY;
    game.spawn();

    // stand at the plaza edge, eye level, facing the terraces
    int fy = game.world.topAt(33, 34);
    float cx = getenv("CAM_X") ? atof(getenv("CAM_X")) : 28.5f;
    float cz = getenv("CAM_Z") ? atof(getenv("CAM_Z")) : 29.5f;
    float cy = getenv("CAM_Y") ? atof(getenv("CAM_Y")) : 0.0f;
    if (cy > 0) game.camPos = v3(cx, cy, cz);
    else game.camPos = v3(cx, (float)game.world.topAt((int)cx, (int)cz) + 1.0f, cz);
    game.setLook(getenv("LOOK_YAW") ? atof(getenv("LOOK_YAW")) : -0.05f,
                 getenv("LOOK_PITCH") ? atof(getenv("LOOK_PITCH")) : -0.50f);
    game.o2 = 100; game.hp = 100;

    const Btn* mb = nullptr; const Btn* pb = nullptr;
    for (const Btn& b : game.buttons()) { if (b.id == BTN_MINE) mb = &b; if (b.id == BTN_PLACE) pb = &b; }
    float mx = mb ? (mb->x + mb->w * 0.5f) / W : 0.9f, my = mb ? (mb->y + mb->h * 0.5f) / H : 0.7f;
    const Btn* setBtn = nullptr;
    for (const Btn& b : game.buttons()) if (b.id == BTN_SET) setBtn = &b;

    float t = 0;
    for (int f = 0; f < N; ++f) {
        InputFrame in; in.width = W; in.height = H;
        auto ev = [&](int type, int id, float x, float y) { TouchEvent e; e.type = type; e.id = id; e.x = x; e.y = y; in.touches.push_back(e); };

        // 0-0.75 s : idle. the sky turns, the planet looms
        // 0.75-2.0 s: sweep right and back, 1:1 with the finger (no damping any more)
        if (f == 44) ev(0, 1, 0.55f, 0.40f);
        if (f > 44 && f <= 82) { float u = (f - 44) / 38.0f; ev(1, 1, 0.55f + 0.085f * u, 0.40f); }
        if (f > 82 && f <= 120) { float u = (f - 82) / 38.0f; ev(1, 1, 0.635f - 0.085f * u, 0.40f); }
        if (f == 121) ev(2, 1, 0.55f, 0.40f);
        // 2.3 s: press MINE on the rock face
        if (f == 138) ev(0, 2, mx, my);
        // 2.6-3.8 s: second finger pans while MINE stays down
        if (f == 154) ev(0, 3, 0.74f, 0.40f);
        if (f > 154 && f < 228) { float u = (f - 154) / 74.0f; ev(1, 3, 0.74f - 0.048f * u, 0.40f); }
        if (f == 228) ev(2, 3, 0.692f, 0.40f);
        if (f == 246) ev(2, 2, mx, my);
        // 4.1-4.3 s: rebuild with the PLACE button
        if (f == 258) ev(0, 4, (pb->x + pb->w * 0.5f) / W, (pb->y + pb->h * 0.5f) / H);
        if (f == 266) ev(2, 4, (pb->x + pb->w * 0.5f) / W, (pb->y + pb->h * 0.5f) / H);
        // 4.6-5.2 s: push the round stick back-left, walking off the rock face
        if (f == 278) ev(0, 5, 0.106f, 0.814f);
        if (f > 266 && f <= 300) { float u = (f - 266) / 34.0f; ev(1, 5, 0.106f - 0.048f * u, 0.814f + 0.076f * u); }
        if (f > 300 && f <= 304) { float u = (f - 300) / 4.0f; ev(1, 5, 0.058f, 0.890f - 0.076f * u); }
        if (f == 302) ev(2, 5, 0.106f, 0.814f);
        // 5.2-5.9 s: tilt up so the gas giant and the ring fill the sky
        if (f == 304) ev(0, 6, 0.62f, 0.52f);
        if (f > 304 && f <= 348) { float u = (f - 304) / 44.0f; ev(1, 6, 0.62f + 0.105f * u, 0.52f - 0.300f * u); }
        if (f == 349) ev(2, 6, 0.725f, 0.22f);

        // 5.9-6.3 s: look straight down at the regolith — the horizon must stay level (no roll)
        if (f == 354) ev(0, 7, 0.60f, 0.35f);
        if (f > 354 && f <= 378) { float u = (f - 354) / 24.0f; ev(1, 7, 0.60f, 0.35f + 0.46f * u); }
        if (f == 379) ev(2, 7, 0.60f, 0.81f);
        // 6.3-6.55 s: back up
        if (f == 382) ev(0, 8, 0.60f, 0.60f);
        if (f > 382 && f <= 396) { float u = (f - 382) / 14.0f; ev(1, 8, 0.60f, 0.60f - 0.30f * u); }
        if (f == 397) ev(2, 8, 0.60f, 0.30f);
        // 6.6-7.1 s: open the settings sheet and drag the sensitivity slider
        if (f == 404) ev(0, 9, (setBtn->x + setBtn->w * 0.5f) / W, (setBtn->y + setBtn->h * 0.5f) / H);
        if (f == 406) ev(2, 9, (setBtn->x + setBtn->w * 0.5f) / W, (setBtn->y + setBtn->h * 0.5f) / H);
        if (f > 410 && f <= 430) {
            float u = (f - 410) / 20.0f;
            float tx = (game.setTrackX_ + game.setTrackW_ * (0.28f + 0.62f * u)) / W;
            float ty2 = game.setTrackY_ / H;
            if (f == 411) ev(0, 10, tx, ty2);
            ev(1, 10, tx, ty2);
        }
        if (f == 437) {
            float ty2 = game.setTrackY_ / H;
            ev(0, 11, 0.5f, 0.92f);            // tap outside the sheet closes it
            ev(2, 11, 0.5f, 0.92f);
        }

        // 7.4-8.0 s: press 挖 and slide the SAME thumb — the block keeps breaking while the view turns
        if (f == 444) ev(0, 12, mx, my);
        if (f > 444 && f <= 478) { float u = (f - 444) / 34.0f; ev(1, 12, mx - 0.070f * u, my - 0.135f * u); }
        if (f == 479) ev(2, 12, mx - 0.070f, my - 0.135f);
        if (f == 483) ev(0, 13, 0.60f, 0.40f);
        if (f > 483 && f <= 492) { float u = (f - 483) / 9.0f; ev(1, 13, 0.60f, 0.40f - 0.10f * u); }
        if (f == 493) ev(2, 13, 0.60f, 0.30f);

        game.update(in, 1.0f / 60.0f);
        t += 1.0f / 60.0f;
        game.render(renderer, t);
        char buf[512];
        snprintf(buf, sizeof(buf), "%s/f_%03d.png", outDir.c_str(), f);
        grab(buf);
        if (f % 20 == 0)
            printf("f%3d yaw=%.2f pitch=%.2f aim=%d(%d,%d,%d) mp=%.2f\n",
                   f, game.yaw, game.pitch, (int)game.aim.hit, game.aim.x, game.aim.y, game.aim.z, game.mineProgress_);
        fflush(stdout);
    }
    printf("done %d frames\n", N);
    return 0;
}
