// jni_main.cpp — Android entry point (NativeActivity + native_app_glue + GLES3).
#include <android_native_app_glue.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/window.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <time.h>
#include <vector>
#include <string>
#include "game.h"
#include "renderer.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "starisle", __VA_ARGS__)

static double nowSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

struct Engine {
    android_app* app = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLSurface surf = EGL_NO_SURFACE;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLConfig cfg = nullptr;
    Game game;
    Renderer renderer;
    bool ready = false;
    int w = 0, h = 0;
    float time = 0;
    std::vector<TouchEvent> touches;
    std::string saveDir;
};

static Engine gEng;

static bool eglInit(Engine& e) {
    e.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (e.dpy == EGL_NO_DISPLAY) return false;
    if (!eglInitialize(e.dpy, nullptr, nullptr)) return false;
    EGLint attr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
                     EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                     EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                     EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 0, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(e.dpy, attr, &e.cfg, 1, &n) || n < 1) return false;
    e.surf = eglCreateWindowSurface(e.dpy, e.cfg, e.app->window, nullptr);
    if (e.surf == EGL_NO_SURFACE) return false;
    EGLint ca[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0, EGL_NONE};
    e.ctx = eglCreateContext(e.dpy, e.cfg, EGL_NO_CONTEXT, ca);
    if (e.ctx == EGL_NO_CONTEXT) return false;
    if (!eglMakeCurrent(e.dpy, e.surf, e.surf, e.ctx)) return false;
    EGLint w = 0, h = 0;
    eglQuerySurface(e.dpy, e.surf, EGL_WIDTH, &w);
    eglQuerySurface(e.dpy, e.surf, EGL_HEIGHT, &h);
    e.w = w; e.h = h;
    LOGI("GL %s | %s | %dx%d", glGetString(GL_VERSION), glGetString(GL_RENDERER), w, h);
    return true;
}

static void eglTerm(Engine& e) {
    if (e.dpy == EGL_NO_DISPLAY) return;
    eglMakeCurrent(e.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (e.ctx != EGL_NO_CONTEXT) eglDestroyContext(e.dpy, e.ctx);
    if (e.surf != EGL_NO_SURFACE) eglDestroySurface(e.dpy, e.surf);
    eglTerminate(e.dpy);
    e.ctx = EGL_NO_CONTEXT; e.surf = EGL_NO_SURFACE; e.dpy = EGL_NO_DISPLAY;
    e.ready = false;
}

static int32_t onInput(android_app* app, AInputEvent* ev) {
    Engine& e = gEng;
    int32_t type = AInputEvent_getType(ev);
    int w = e.app->window ? ANativeWindow_getWidth(e.app->window) : 1;
    int h = e.app->window ? ANativeWindow_getHeight(e.app->window) : 1;
    if (w <= 0) w = 1;
    if (h <= 0) h = 1;
    if (type == AINPUT_EVENT_TYPE_MOTION) {
        int32_t act = AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_MASK;
        if (act == AMOTION_EVENT_ACTION_DOWN || act == AMOTION_EVENT_ACTION_POINTER_DOWN) {
            int idx = (AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            if (act == AMOTION_EVENT_ACTION_DOWN) idx = 0;
            int id = AMotionEvent_getPointerId(ev, idx);
            e.touches.push_back({0, id, AMotionEvent_getX(ev, idx) / w, AMotionEvent_getY(ev, idx) / h});
        } else if (act == AMOTION_EVENT_ACTION_MOVE) {
            size_t cnt = AMotionEvent_getPointerCount(ev);
            for (size_t i = 0; i < cnt; ++i) {
                int id = AMotionEvent_getPointerId(ev, (int)i);
                e.touches.push_back({1, id, AMotionEvent_getX(ev, (int)i) / w, AMotionEvent_getY(ev, (int)i) / h});
            }
        } else if (act == AMOTION_EVENT_ACTION_CANCEL) {
            // the system took the gesture away (notification shade, back gesture, window focus loss):
            // tell the game to drop every pointer so nothing stays "held" forever
            e.touches.push_back({3, 0, 0.0f, 0.0f});
        } else if (act == AMOTION_EVENT_ACTION_UP || act == AMOTION_EVENT_ACTION_POINTER_UP) {
            int idx = (AMotionEvent_getAction(ev) & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
            if (act == AMOTION_EVENT_ACTION_UP) idx = 0;
            int id = AMotionEvent_getPointerId(ev, idx);
            e.touches.push_back({2, id, AMotionEvent_getX(ev, idx) / w, AMotionEvent_getY(ev, idx) / h});
        }
        return 1;
    }
    if (type == AINPUT_EVENT_TYPE_KEY) {
        int32_t code = AKeyEvent_getKeyCode(ev);
        if (code == AKEYCODE_BACK && AKeyEvent_getAction(ev) == AKEY_EVENT_ACTION_UP) {
            ANativeActivity_finish(app->activity);
            return 1;
        }
    }
    return 0;
}

static void onCmd(android_app* app, int32_t cmd) {
    Engine& e = gEng;
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window && !e.ready) {
                e.app = app;
                if (!eglInit(e)) { LOGI("EGL init failed"); return; }
                std::string err;
                if (!e.renderer.init(&err)) {
                    LOGI("renderer init failed: %s", err.c_str());
                    // leave a breadcrumb on disk: a black screen with no log is undebuggable
                    FILE* f = fopen((gEng.saveDir + "/last_error.txt").c_str(), "wb");
                    if (f) { fprintf(f, "renderer init failed: %s\n", err.c_str()); fclose(f); }
                    return;
                }
                e.game.resize(e.w, e.h);
                e.game.world.markAllDirty();
                e.game.freeCam = false;
                e.ready = true;
                ANativeActivity_setWindowFlags(app->activity,
                    AWINDOW_FLAG_FULLSCREEN | AWINDOW_FLAG_KEEP_SCREEN_ON, 0);
                LOGI("engine ready");
            }
            break;
        case APP_CMD_GAINED_FOCUS:
            e.game.audio_.setPlaying(true);
            break;
        case APP_CMD_LOST_FOCUS:
            e.game.audio_.setPlaying(false);
            break;
        case APP_CMD_TERM_WINDOW:
            if (e.ready) { e.renderer.shutdown(); eglTerm(e); }
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONFIG_CHANGED: {
            if (e.ready && app->window) {
                int w = ANativeWindow_getWidth(app->window);
                int h = ANativeWindow_getHeight(app->window);
                if (w != e.w || h != e.h) {
                    e.w = w; e.h = h;
                    e.game.resize(w, h);
                }
            }
        } break;
        default: break;
    }
}

static void frame() {
    Engine& e = gEng;
    if (e.dpy == EGL_NO_DISPLAY || e.surf == EGL_NO_SURFACE) return;
    // the window keeps resizing while the system bars / cutout insets settle, so track the
    // real surface size every frame instead of trusting the last resize event (avoids black bands)
    {
        EGLint sw = 0, sh = 0;
        eglQuerySurface(e.dpy, e.surf, EGL_WIDTH, &sw);
        eglQuerySurface(e.dpy, e.surf, EGL_HEIGHT, &sh);
        if (sw > 0 && sh > 0 && (sw != e.w || sh != e.h)) {
            LOGI("surface resized %dx%d -> %dx%d", e.w, e.h, sw, sh);
            e.w = sw; e.h = sh;
            e.game.resize(sw, sh);
        }
    }
    static double last = 0;
    double t = nowSec();
    float dt = last > 0 ? (float)(t - last) : 0.016f;
    if (dt > 0.1f) dt = 0.1f;
    last = t;
    e.time += dt;

    InputFrame in;
    in.width = e.w; in.height = e.h;
    in.touches.swap(e.touches);
    e.touches.clear();
    e.game.update(in, dt);
    e.game.render(e.renderer, e.time);
    eglSwapBuffers(e.dpy, e.surf);
}

void android_main(android_app* app) {
    // these three are the whole reason the game ever gets a window: without onAppCmd the
    // APP_CMD_INIT_WINDOW never arrives, EGL is never created and the screen stays black
    app->onAppCmd = onCmd;
    app->onInputEvent = onInput;
    gEng.app = app;
    gEng.saveDir = app->activity && app->activity->internalDataPath ? app->activity->internalDataPath : "/data/local/tmp";
    gEng.game.init(1, 1, gEng.saveDir.c_str(), true);

    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        int timeout = gEng.ready ? 0 : 20;
        if (ALooper_pollOnce(timeout, nullptr, &events, (void**)&source) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) break;
        }
        if (gEng.ready) {
            frame();
        } else if (app->window) {
            // a window exists but we never got a usable context: retry every ~200 ms instead of
            // sitting on a black screen forever
            static double lastTry = 0;
            double tNow = nowSec();
            if (tNow - lastTry > 0.2) {
                lastTry = tNow;
                onCmd(app, APP_CMD_INIT_WINDOW);
                LOGI("retry init, ready=%d", (int)gEng.ready);
            }
        }
    }
    gEng.game.audio_.shutdown();
    if (gEng.ready) { gEng.renderer.shutdown(); eglTerm(gEng); }
}
