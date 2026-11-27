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



static void writeWav(const std::string& path, const std::vector<float>& buf, int sr) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    fwrite("RIFF", 1, 4, f);
    uint32_t sz = (uint32_t)(buf.size() * 2); fwrite(&sz, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    uint32_t fmtsz = 16; fwrite(&fmtsz, 4, 1, f);
    uint16_t fmt = 1, ch = 1; fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f);
    uint32_t rate = (uint32_t)sr; fwrite(&rate, 4, 1, f);
    uint32_t br = (uint32_t)sr * 2; fwrite(&br, 4, 1, f);
    uint16_t ba = 2; fwrite(&ba, 2, 1, f);
    uint16_t bits = 16; fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f);
    uint32_t dsz = (uint32_t)(buf.size() * 2); fwrite(&dsz, 4, 1, f);
    for (float v : buf) {
        int16_t s = (int16_t)((v > 1 ? 1 : (v < -1 ? -1 : v)) * 32000.0f);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    int W = 1280, H = 720;
    std::string outDir = ".";
    int N = 700;
    if (argc > 1) outDir = argv[1];
    if (argc > 2) N = atoi(argv[2]);
    if (argc > 3) { W = atoi(argv[3]); H = atoi(argv[4]); }
    mkdir(outDir.c_str(), 0755);
    if (!initEgl(W, H)) return 1;
    static Game game;
    static Renderer renderer;
    std::string err;
    if (!renderer.init(&err)) { printf("init failed:\n%s\n", err.c_str()); return 1; }
    game.init(W, H, outDir.c_str(), false);
    game.freeCam = false;

    const int sr = game.audio_.sampleRate();
    std::vector<float> sound;                       // stereo, grown frame by frame

    auto findBtn = [&](int id) -> const Btn* {
        for (const Btn& b : game.buttons()) if (b.id == id) return &b;
        return nullptr;
    };
    auto center = [&](int id, float& nx, float& ny) {
        const Btn* b = findBtn(id);
        if (!b) { nx = 0.5f; ny = 0.5f; return false; }
        nx = (b->x + b->w * 0.5f) / W; ny = (b->y + b->h * 0.5f) / H;
        return true;
    };

    float chinx = 0.5f, chiny = 0.5f;
    float sigx = 0, sigy = 0;                        // settings gear
    float bagx = 0, bagy = 0;
    float minex = 0, miney = 0;
    float musicX = 0, musicY = 0, layX = 0, layY = 0, backX = 0, backY = 0;

    float t = 0;
    for (int f = 0; f < N; ++f) {
        InputFrame in; in.width = W; in.height = H;
        auto ev = [&](int type, int id, float x, float y) { TouchEvent e; e.type = type; e.id = id; e.x = x; e.y = y; in.touches.push_back(e); };

        // ---- 0.0-1.5 s: the logo fades in, holds, and a tap cuts it short
        if (f == 78) { ev(0, 1, 0.5f, 0.5f); ev(2, 1, 0.5f, 0.5f); }
        // ---- 1.5-2.4 s: title screen
        if (f == 96) center(BTN_CONTINUE, chinx, chiny);
        if (f == 118) { ev(0, 2, chinx, chiny); }
        if (f == 124) {
            ev(2, 2, chinx, chiny);
            center(BTN_BAG, bagx, bagy);
            center(BTN_MINE, minex, miney);
            center(BTN_SET, sigx, sigy);
        }
        // ---- 2.6-3.6 s: walk to the terrace wall
        if (f == 160) ev(0, 3, 0.186f, 0.814f);
        if (f == 161) ev(1, 3, 0.186f, 0.814f);
        if (f > 161 && f <= 198) { float u = (f - 161) / 37.0f; ev(1, 3, 0.186f, 0.814f - 0.098f * u); }
        if (f == 199) ev(2, 3, 0.186f, 0.716f);
        // ---- 3.6-4.9 s: hold 挖 on the rock, shards fly, thumb still pans
        if (f == 212) ev(0, 4, minex, miney);
        if (f > 226 && f <= 262) { float u = (f - 226) / 36.0f; ev(1, 4, minex - 0.038f * u, miney + 0.030f * u); }
        if (f == 263) ev(1, 4, minex, miney);
        if (f == 282) ev(2, 4, minex, miney);
        // ---- 4.9-5.9 s: open the pack, put a block into the selected slot, close
        if (f == 294 && bagx > 0) { ev(0, 5, bagx, bagy); ev(2, 5, bagx, bagy); }
        if (f == 306) {
            float cx2, cy2;
            if (center(BTN_INV_BASE + (int)B_CRYSTAL - 1, cx2, cy2)) { ev(0, 6, cx2, cy2); ev(2, 6, cx2, cy2); }
        }
        if (f == 330 && backX == 0) { center(BTN_INV_CLOSE, backX, backY); }
        if (f == 334 && backX > 0) { ev(0, 7, backX, backY); ev(2, 7, backX, backY); }
        // ---- 5.9-7.3 s: settings sheet: drag the music fader down, then jump into layout editing
        if (f == 344 && sigx > 0) { ev(0, 8, sigx, sigy); ev(2, 8, sigx, sigy); }
        if (f == 356) {
            game.layout();
            // the layout button lives on the settings sheet, it is hit-tested by rect not by id
            layX = (game.setLayX_ + game.setLayW_ * 0.5f) / W;
            layY = (game.setLayY_ + game.setLayH_ * 0.5f) / H;
            musicX = (game.setTrackX_ + game.setTrackW_ * 0.62f) / W;
            musicY = (game.setTrackY_ + game.setTrackGap_) / H;
        }
        if (f == 364) ev(0, 9, musicX, musicY);
        if (f > 364 && f <= 384) { float u = (f - 364) / 20.0f; ev(1, 9, musicX - 0.22f * u, musicY); }
        if (f == 385) ev(2, 9, musicX - 0.22f, musicY);
        if (f == 398 && layX > 0) { ev(0, 10, layX, layY); ev(2, 10, layX, layY); }
        // ---- 7.3-8.6 s: drag the jump button up-left, save, done
        if (f == 410) {
            float jx, jy;
            if (center(BTN_JUMP, jx, jy)) { ev(0, 11, jx, jy); }
        }
        if (f > 410 && f <= 448) { float u = (f - 410) / 38.0f; ev(1, 11, 0.86f - 0.10f * u, 0.50f - 0.08f * u); }
        if (f == 449) ev(2, 11, 0.76f, 0.42f);
        if (f == 462) { float sx, sy; if (center(BTN_LAY_SAVE, sx, sy)) { ev(0, 12, sx, sy); ev(2, 12, sx, sy); } }
        if (f == 492) { float dx, dy; if (center(BTN_LAY_DONE, dx, dy)) { ev(0, 13, dx, dy); ev(2, 13, dx, dy); } }
        // ---- 8.6-11 s: back in the world, look around and dig once more
        if (f == 520) ev(0, 14, 0.60f, 0.45f);
        if (f > 520 && f <= 556) { float u = (f - 520) / 36.0f; ev(1, 14, 0.60f + 0.18f * u, 0.45f - 0.10f * u); }
        if (f == 557) ev(2, 14, 0.78f, 0.35f);
        if (f == 586) { float mx2, my2; if (center(BTN_MINE, mx2, my2)) { ev(0, 15, mx2, my2); } }
        if (f > 600 && f <= 640) { float u = (f - 600) / 40.0f; ev(1, 15, 0.86f - 0.03f * u, 0.62f - 0.02f * u); }
        if (f == 660) ev(2, 15, 0.83f, 0.60f);

        game.update(in, 1.0f / 60.0f);

        // pull one frame worth of audio out of the same mixer the phone uses
        int af = sr / 60;
        std::vector<float> blk((size_t)af * 2, 0.0f);
        game.audio_.mix(blk.data(), af);
        for (int i = 0; i < af; ++i) sound.push_back((blk[i * 2] + blk[i * 2 + 1]) * 0.5f);

        t += 1.0f / 60.0f;
        game.render(renderer, t);
        char buf[512];
        snprintf(buf, sizeof(buf), "%s/f_%03d.png", outDir.c_str(), f);
        grab(buf);
        fflush(stdout);
    }
    writeWav(outDir + "/sound.wav", sound, sr);
    printf("done %d frames, wav %zu samples\n", N, sound.size());
    return 0;
}
