// preview_main.cpp — desktop headless build of the same engine.
// Renders real frames offscreen through EGL surfaceless + llvmpipe and writes PNGs.
#include "game.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <zlib.h>
#include <sys/stat.h>
#include <string>
#include <cstring>
#include <vector>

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
    EGLint ca[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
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
    printf("GL: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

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

static void aim(Game& g, V3 eye, V3 target) {
    V3 d = norm(target - eye);
    g.camPos = v3(eye.x, eye.y - 1.62f, eye.z);
    g.setLook(atan2f(d.x, -d.z), asinf(clampf(d.y, -1.0f, 1.0f)));
}

static void grab(const std::string& path) {
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFinish();
    std::vector<uint8_t> pix((size_t)g_w * g_h * 4);
    glReadPixels(0, 0, g_w, g_h, GL_RGBA, GL_UNSIGNED_BYTE, pix.data());
    // flip vertically for PNG
    std::vector<uint8_t> flip((size_t)g_w * g_h * 4);
    for (int y = 0; y < g_h; ++y) memcpy(&flip[(size_t)y * g_w * 4], &pix[(size_t)(g_h - 1 - y) * g_w * 4], (size_t)g_w * 4);
    writePng(path, flip, g_w, g_h);
    GLenum e = glGetError();
    if (e != GL_NO_ERROR) printf("gl error 0x%x on %s\n", e, path.c_str());
}

int main(int argc, char** argv) {
    int W = 1280, H = 720;
    std::string outDir = ".";
    int frames = -1;
    if (argc > 1) outDir = argv[1];
    if (argc > 2) frames = atoi(argv[2]);
    if (argc > 3) { W = atoi(argv[3]); H = atoi(argv[4]); }
    mkdir(outDir.c_str(), 0755);
    std::string shotDir = outDir + "/frames";
    mkdir(shotDir.c_str(), 0755);

    if (!initEgl(W, H)) return 1;
    static Game game;
    static Renderer renderer;
    std::string err;
    if (!renderer.init(&err)) { printf("renderer init failed:\n%s\n", err.c_str()); return 1; }
    game.init(W, H, outDir.c_str(), true);
    game.freeCam = true;
    game.screen_ = SC_PLAY;

    V3 center = v3(32, 26, 32);
    float t = 0;
    int idx = 0;
    InputFrame empty; empty.width = W; empty.height = H;

    // scene timings (seconds per frame)
    struct SceneInfo { const char* name; int count; float fps; };
    SceneInfo scenes[5] = {{"orbit", 96, 12.0f}, {"camp", 72, 12.0f}, {"editor", 48, 12.0f}, {"crack", 24, 12.0f}, {"hero", 1, 12.0f}};
    if (getenv("LANG_UI") && getenv("LANG_UI")[0] == 'e') game.lang = LANG_EN;
    const char* only = getenv("ONLY");
    for (int s = 0; s < 5; ++s) {
        if (only && strcmp(only, scenes[s].name) != 0) continue;
        if (frames > 0) scenes[s].count = std::min(scenes[s].count, frames);
        for (int f = 0; f < scenes[s].count; ++f) {
            float u = (float)f / std::max(1, scenes[s].count - 1);
            if (s == 0) {
                float a = 0.55f + u * 1.9f;
                float ey = -18.0f + u * 40.0f;          // rise from under the island to above it
                V3 eye = center + v3(cosf(a) * 52.0f, ey, sinf(a) * 52.0f);
                aim(game, eye, center + v3(0, 2.5f - u * 3.0f, 0));
            } else if (s == 1) {
                int fy = game.world.topAt(30, 34);
                float ox = getenv("CAM_DX") ? atof(getenv("CAM_DX")) : 0.0f;
                float oz = getenv("CAM_DZ") ? atof(getenv("CAM_DZ")) : 0.0f;
                V3 eye = v3(33.2f + ox - u * 1.1f, (float)fy + 1.75f + 0.02f * sinf(u * 12.0f), 37.8f + oz - u * 0.6f);
                aim(game, eye, v3(26.5f, (float)fy + 1.9f, 29.0f));
            } else if (s == 2) {
                // low glide along the terrace edge, planet filling the sky
                float a = 3.9f + u * 0.55f;
                V3 eye = center + v3(cosf(a) * 27.0f, 21.5f + u * 1.2f, sinf(a) * 27.0f);
                aim(game, eye, center + v3(0, 3.0f, 0));
            } else if (s == 4) {
                // key-art camera: transparent background, no HUD
                float hd = getenv("CAM_DIST") ? atof(getenv("CAM_DIST")) : 44.0f;
                float ha = getenv("CAM_YAW") ? atof(getenv("CAM_YAW")) : 3.65f;
                float hy = getenv("CAM_HEIGHT") ? atof(getenv("CAM_HEIGHT")) : -5.0f;
                V3 eye = center + v3(cosf(ha) * hd, hy, sinf(ha) * hd);
                aim(game, eye, center + v3(0, -1.0f, 0));
            } else {
                // close-up on a camp floor block being broken
                int fy = game.world.topAt(31, 36);
                V3 tgt = v3(31.5f, (float)fy + 0.5f, 36.5f);
                float a = 0.75f + u * 0.4f;
                V3 eye = v3(tgt.x + cosf(a) * 3.6f, (float)fy + 1.55f, tgt.z + sinf(a) * 3.6f);
                aim(game, eye, tgt);
                if (f == 0) printf("  crack aim hit=%d at (%d,%d,%d) n=(%d,%d,%d)\n",
                                   (int)game.aim.hit, game.aim.x, game.aim.y, game.aim.z, game.aim.nx, game.aim.ny, game.aim.nz);
            }
            game.previewMineProgress = (s == 3) ? (0.05f + u * 0.95f) : -1.0f;
            game.hideSky = (s == 4);
            game.hideHud = (s == 4);
            if (getenv("NOPROG")) game.previewMineProgress = -1.0f;
            game.update(empty, 1.0f / 60.0f);
            t += 1.0f / 60.0f;
            game.render(renderer, t);
            char buf[512];
            snprintf(buf, sizeof(buf), "%s/%s_%03d.png", shotDir.c_str(), scenes[s].name, f);
            grab(buf);
            if (s == 3 && f == 0) printf("  post-update aim hit=%d (%d,%d,%d) n=(%d,%d,%d) mp=%.2f\n",
                                         (int)game.aim.hit, game.aim.x, game.aim.y, game.aim.z,
                                         game.aim.nx, game.aim.ny, game.aim.nz, game.previewMineProgress);
            idx++;
            printf("frame %s %d/%d\n", scenes[s].name, f + 1, scenes[s].count);
            fflush(stdout);
        }
    }
    printf("done %d frames\n", idx);
    return 0;
}
