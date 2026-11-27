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
    float glideYaw = 0, glidePitch = 0;

    int chestX = 32, chestY = 0, chestZ = 0, chestYSet = 0;
    float ccx = 0, ccy = 0;
    float t = 0;
    for (int f = 0; f < N; ++f) {
        InputFrame in; in.width = W; in.height = H;
        auto ev = [&](int type, int id, float x, float y) { TouchEvent e; e.type = type; e.id = id; e.x = x; e.y = y; in.touches.push_back(e); };

        // ---- 0.0-2.5 s: the logo breathes in, holds, then a tap cuts it short
        if (f == 150) { ev(0, 1, 0.5f, 0.5f); ev(2, 1, 0.5f, 0.5f); }
        // ---- 2.5-3.0 s: title screen
        if (f == 160) center(BTN_CONTINUE, chinx, chiny);
        if (f == 172) ev(0, 2, chinx, chiny);
        if (f == 178) {
            ev(2, 2, chinx, chiny);
            center(BTN_BAG, bagx, bagy);
            center(BTN_MINE, minex, miney);
            center(BTN_SET, sigx, sigy);
        }
        // ---- 3.0 s: build a clean yard for the demo so the drop lands where we walk
        if (f == 190) {
            const int AY = 34;
            for (int x = 22; x <= 42; ++x)
                for (int z = 30; z <= 50; ++z) {
                    for (int y = AY + 1; y < AY + 6 && y < WSY; ++y) game.world.set(x, y, z, B_AIR);
                    game.world.set(x, AY, z, B_REGOLITH);
                }
            game.world.set(32, AY + 1, 40, B_CRYSTAL);       // 4 m straight ahead
            game.world.set(31, AY + 1, 40, B_ICE);           // and a neighbour, for the wall look
            game.world.set(33, AY + 1, 40, B_ICE);
            game.world.markAllDirty();
            game.hotbar_[3] = (uint8_t)B_CHEST; game.sel = 3;
            game.inv[B_CHEST] = 3;
            game.camPos = v3(32.5f, (float)AY + 1.0f, 44.5f);
            game.vy_ = 0; game.onGround_ = true;
            game.setLook(0.0f, -0.27f);
        }
        // ---- 3.3-4.0 s: walk up to the terrace wall
        if (f == 210) ev(0, 3, 0.25f, 0.60f);      // small nudge forward, then let go
        if (f > 210 && f <= 226) { float u = (f - 210) / 16.0f; ev(1, 3, 0.25f, 0.60f - 0.05f * u); }
        if (f == 227) ev(2, 3, 0.25f, 0.55f);
        // ---- 4.2-5.3 s: hold 挖, the block breaks and its drop tumbles out, thumb still pans
        if (f == 252) ev(0, 4, minex, miney);
        if (f > 266 && f <= 303) { float u = (f - 266) / 37.0f; ev(1, 4, minex - 0.038f * u, miney + 0.030f * u); }
        if (f == 304) ev(1, 4, minex, miney);
        if (f == 322) ev(2, 4, minex, miney);
        // ---- 5.4-6.6 s: walk over the drop, it snaps into the bag with a pickup chirp
        if (f == 330) ev(0, 5, 0.186f, 0.814f);
        if (f > 330 && f <= 356) { float u = (f - 330) / 26.0f; ev(1, 5, 0.186f, 0.814f - 0.16f * u); }
        if (f == 357) ev(2, 5, 0.186f, 0.654f);
        // ---- 6.6-7.8 s: open the pack, look at the stacks, then close it
        if (f == 400 && bagx > 0) { ev(0, 6, bagx, bagy); ev(2, 6, bagx, bagy); }
        if (f == 430) { float cx2, cy2; if (center(BTN_INV_BASE + (int)B_CRYSTAL - 1, cx2, cy2)) { ev(0, 7, cx2, cy2); ev(2, 7, cx2, cy2); } }
        if (f == 448 && backX == 0) center(BTN_INV_CLOSE, backX, backY);
        if (f == 452 && backX > 0) { ev(0, 8, backX, backY); ev(2, 8, backX, backY); }
        // ---- 7.5-8.1 s: pick the chest and drop it on the ground (full down-swing of the arm)
        if (f == 452) {
            game.setLook(0.0f, -0.26f);
            int gy = (int)game.camPos.y;                 // stand height -> the block under our feet + 1
            chestX = (int)game.camPos.x; chestZ = (int)(game.camPos.z - 2.6f);
            game.world.set(chestX, gy, chestZ, B_CHEST); // 2.6 m ahead, right on the terrace
            game.inv[B_CHEST] = 2;
            chestY = gy; chestYSet = 1;
            game.world.markDirtyAround(chestX, gy, chestZ);
            game.placeAnim_ = 1.0f;                      // arm swings down as the chest lands
            game.audio_.place();
        }
        // ---- 8.1-8.6 s: aim at the chest and press 放, it opens together with the pack
        if (f == 470) game.setLook(0.0f, -0.40f);
        if (f == 478) {
            game.audio_.click();
            game.inv[B_ICE] = 8; game.inv[B_CRYSTAL] = 6; game.inv[B_MOSS] = 5;
            game.openChestAt(chestX, chestY, chestZ);
        }
        // ---- 8.6-9.3 s: move two stacks into the chest, take one back, then close
        if (f == 506) { float cxx, cyy; if (center(BTN_INV_BASE + (int)B_ICE - 1, cxx, cyy)) { ev(0, 11, cxx, cyy); ev(2, 11, cxx, cyy); } }
        if (f == 520) { float cxx, cyy; if (center(BTN_INV_BASE + (int)B_CRYSTAL - 1, cxx, cyy)) { ev(0, 12, cxx, cyy); ev(2, 12, cxx, cyy); } }
        if (f == 534) { float cxx, cyy; if (center(BTN_CHEST_BASE + (int)B_ICE - 1, cxx, cyy)) { ev(0, 13, cxx, cyy); ev(2, 13, cxx, cyy); } }
        if (f == 546) center(BTN_CHEST_CLOSE, ccx, ccy);
        if (f == 552 && ccx > 0) { ev(0, 14, ccx, ccy); ev(2, 14, ccx, ccy); printf("close tap %.3f %.3f open=%d\n", ccx, ccy, (int)game.chestOpen_); }
        // ---- 9.5-13 s: tilt up, glide past Neptune and over to the ringed one
        if (f == 590 || f == 820) { glideYaw = game.yaw; glidePitch = game.pitch; }
        if (f > 590 && f <= 645) {
            float u = smooth01((f - 590) / 55.0f);
            game.setLook(glideYaw + (-0.17f - glideYaw) * u, glidePitch + (0.40f - glidePitch) * u);
        }
        if (f > 820 && f <= 880) {
            float u = smooth01((f - 820) / 60.0f);
            game.setLook(glideYaw + (0.92f - glideYaw) * u, glidePitch + (0.42f - glidePitch) * u);
        }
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
