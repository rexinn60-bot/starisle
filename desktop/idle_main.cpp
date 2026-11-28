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
    game.spawn();
    float cx = 28.5f, cz = 29.5f;
    game.camPos = v3(cx, (float)game.world.topAt((int)cx, (int)cz) + 1.0f, cz);
    game.setLook(-0.10f, -0.55f);      // slight down-tilt: nearby blocks make any jitter obvious
    game.o2 = 100; game.hp = 100;
    game.screen_ = getenv("MENU") ? SC_MENU : SC_PLAY;
    if (getenv("SPLASH")) { game.screen_ = SC_SPLASH; game.splashT_ = 1.2f; }
    if (getenv("SAVES")) game.savesOpen_ = true;
    if (getenv("SETTINGS")) game.settingsOpen_ = true;
    if (getenv("INV")) game.invOpen_ = true;
    if (getenv("BAG")) {                      // pack with a full-ish bag and its hotbar row
        game.screen_ = SC_PLAY; game.invOpen_ = true;
        game.inv[B_REGOLITH] = 32; game.inv[B_ROCK] = 11; game.inv[B_CRYSTAL] = 6;
        game.inv[B_METAL] = 4; game.inv[B_COPPER] = 9; game.inv[B_SAND] = 7;
        game.inv[B_MOSS] = 3; game.inv[B_TABLE] = 1; game.inv[B_CHEST] = 2;
        for (int i = 0; i < 9; ++i) game.hotbar_[i] = (uint8_t)(i < 5 ? (i + 1) : 0);
        game.sel = 2;
    }
    if (getenv("BAGDRAG")) {                  // the stack lifted by a finger, mid-drag
        game.screen_ = SC_PLAY; game.invOpen_ = true;
        game.inv[B_REGOLITH] = 32; game.inv[B_ROCK] = 11; game.inv[B_CRYSTAL] = 6;
        game.inv[B_COPPER] = 9; game.inv[B_METAL] = 4;
        for (int i = 0; i < 5; ++i) game.hotbar_[i] = (uint8_t)(i + 1);
        game.sel = 2; game.layout();
        game.bagDragPtr_ = 21; game.bagDragFrom_ = -1; game.bagDragged_ = true;
        game.bagDragBlk_ = B_COPPER;
        game.bagDragX_ = game.invHotX_ + 5 * (game.invHotS_ + game.invHotG_) + game.invHotS_ * 0.5f;
        game.bagDragY_ = game.invHotY_ + game.invHotS_ * 0.75f;
    }
    if (getenv("INTRO")) { game.screen_ = SC_INTRO; game.introT_ = atof(getenv("INTRO")); }
    if (getenv("CRAFT")) {
        game.screen_ = SC_PLAY;
        game.inv[B_COPPER] = 7; game.inv[B_ROCK] = 5; game.inv[B_METAL] = 4;
        game.inv[B_CRYSTAL] = 2; game.inv[B_SAND] = 6; game.inv[B_LAMP] = 1;
        game.openTableAt(0, 0, 0);
        game.craftSel_ = atoi(getenv("CRAFT"));
    }
    if (getenv("TABLEW")) {                  // the table standing in the world, aimed at
        game.world.set(35, game.world.topAt(35, 36) + 1, 36, B_TABLE);
        game.world.set(35, game.world.topAt(35, 36) + 2, 36, B_TABLE);
        game.camPos = v3(35.0f, (float)game.world.topAt(35, 38) + 1.0f, 38.0f);
        game.setLook(0.0f, -0.42f);
        game.placeAnim_ = 0.0f;
    }
    if (getenv("DROP")) {
        // a few freshly broken blocks lying on the ground in front of the camera
        game.setLook(-0.10f, -0.22f);
        float gy = (float)game.world.topAt((int)game.camPos.x, (int)game.camPos.z - 3) + 0.2f;
        const uint8_t kinds[3] = {B_REGOLITH, B_CRYSTAL, B_ICE};
        for (int i = 0; i < 3; ++i) {
            Drop d;
            d.p = v3(game.camPos.x - 0.9f + 0.8f * (float)i, gy, game.camPos.z - 2.6f);
            d.blk = kinds[i]; d.rest = true; d.t = 0.5f * (float)i; d.spin = 0.8f + 0.5f * (float)i;
            game.drops_.push_back(d);
        }
    }
    if (getenv("CHEST")) {
        // stand in front of a chest, both panels up, a few things already inside
        game.setLook(-0.10f, -0.30f);
        float gy = (float)game.world.topAt((int)game.camPos.x, (int)game.camPos.z - 2) + 1.0f;
        int bx = (int)game.camPos.x, bz = (int)game.camPos.z - 2;
        game.world.set(bx, (int)gy, bz, B_CHEST);
        game.world.markDirtyAround(bx, (int)gy, bz);
        game.openChestAt(bx, (int)gy, bz);
        game.chests_[0].cnt[B_ICE] = 6;
        game.chests_[0].cnt[B_CRYSTAL] = 3;
        game.inv[B_CHEST] = 2; game.inv[B_COPPER] = 9; game.inv[B_MOSS] = 4; game.inv[B_SAND] = 7;
    }
    if (getenv("CHESTW")) {
        // a chest standing on the ground, arm mid-swing, no panels
        game.setLook(-0.10f, -0.34f);
        int bx = (int)game.camPos.x, bz = (int)game.camPos.z - 2;
        int gy = (int)game.world.topAt(bx, bz) + 1;
        game.world.set(bx, gy, bz, B_CHEST);
        game.world.set(bx + 1, gy, bz, B_COPPER);
        game.world.markDirtyAround(bx, gy, bz);
        game.inv[B_CHEST] = 2; game.inv[B_COPPER] = 9;
        game.placeAnim_ = 0.45f;
    }
    if (getenv("LAYOUT")) { game.layoutEdit_ = true; game.lox_[1] = -60; game.loy_[1] = -40; }
    if (getenv("SKY")) { game.setLook(-0.166f, 0.433f); game.hideHud = true; }   // Neptune
    if (getenv("SKY2")) { game.setLook(1.750f, 0.400f); game.hideHud = true; }  // Saturn
    if (getenv("SKYN") || getenv("SKYS")) {
        game.freeCam = true; game.hideHud = true; game.camPos.y += 70;
        game.setLook(getenv("SKYS") ? 1.750f : -0.166f, getenv("SKYS") ? 0.400f : 0.433f);
    }
    game.layout();

    float t = 0, lo = 1e9f, hi = -1e9f;
    for (int f = 0; f < N; ++f) {
        InputFrame in; in.width = W; in.height = H;
        auto ev = [&](int type, int id, float x, float y) { TouchEvent e; e.type = type; e.id = id; e.x = x; e.y = y; in.touches.push_back(e); };
        // 0-2.6 s stand still; 2.6-4.0 s walk forward past the stick; 4.0 s+ stand still again
        if (f == 156) ev(0, 5, 0.106f, 0.814f);
        if (f > 156 && f <= 236) { float u = (f - 156) / 80.0f; ev(1, 5, 0.106f, 0.814f - 0.090f * (u < 0.25f ? u / 0.25f : 1.0f)); }
        if (f == 237) ev(2, 5, 0.106f, 0.724f);
        game.update(in, 1.0f / 60.0f);
        t += 1.0f / 60.0f;
        if (f >= 0 && f < 156) { if (game.camPos.y < lo) lo = game.camPos.y; if (game.camPos.y > hi) hi = game.camPos.y; }
        game.render(renderer, t);
        char buf[512];
        snprintf(buf, sizeof(buf), "%s/f_%03d.png", outDir.c_str(), f);
        grab(buf);
        if (f % 30 == 0) printf("f%3d y=%.4f ground=%d\n", f, game.camPos.y, (int)game.onGround_);
        fflush(stdout);
    }
    printf("idle y span %.5f (%.4f..%.4f)\n", hi - lo, lo, hi);
    return 0;
}
