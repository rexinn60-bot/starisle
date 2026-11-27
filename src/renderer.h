// renderer.h — GLES3 renderer: sky, voxel chunks, 2D UI, selection box.
#pragma once
#include "starlib.h"
#include "world.h"
#include <GLES3/gl3.h>

struct ChunkGpu { GLuint vao = 0, vbo = 0, ibo = 0; int count = 0; };

class Renderer {
public:
    bool init(std::string* err);
    void shutdown();
    void setViewport(int w, int h) { vw_ = w; vh_ = h; glViewport(0, 0, w, h); }

    void syncWorld(World& w);
    void drawSky(const M4& invVP, V3 cam, float time, float spin = 0.0f);
    void drawWorld(const M4& vp, V3 cam, float time);
    void drawHighlight(int x, int y, int z, const M4& vp, float progress, int nx, int ny, int nz);
    // a small textured cube in the world: dropped items bobbing on the ground
    void drawBlockItem(const M4& vp, V3 c, float size, int tile, float spin, float time);
    // first-person arm, minecraft framing: bottom right, swinging when you dig
    void drawArm(const M4& vp, V3 eye, V3 fwd, V3 up, float swing, float walkPhase, float walkAmp);

    // ---- 2D ui (pixel coords, y down)
    void uiBegin(int w, int h);
    void uiRect(float x, float y, float w, float h, float r, float g, float b, float a);
    void uiIcon(float x, float y, float w, float h, int tile, float r, float g, float b, float a);
    void uiFrame(float x, float y, float w, float h, float t, float r, float g, float b, float a);
    void uiTri(float x0, float y0, float x1, float y1, float x2, float y2, float r, float g, float b, float a);
    void uiCircle(float cx, float cy, float rad, float r, float g, float b, float a, int segs = 40);
    void uiRing(float cx, float cy, float rad, float thick, float r, float g, float b, float a, int segs = 48);
    void uiArc(float cx, float cy, float rad, float thick, float a0, float a1, float r, float g, float b, float a, int segs = 20);
    void uiText(float x, float y, float px, const std::string& text, float r, float g, float b, float a);
    float uiTextWidth(float px, const std::string& text);
    // mixed ascii + CJK (bilingual HUD); px is the 5x7 ascii scale
    void uiTextAuto(float x, float y, float px, const std::string& text, float r, float g, float b, float a);
    float uiTextAutoWidth(float px, const std::string& text);
    float uiTextAutoHeight(float px);
    void drawCrack(int x, int y, int z, const M4& vp, float progress, int nx, int ny, int nz);
    void uiEnd();

    Font font;
    GLuint cjkTex() const { return cjkTex_; }
    GLuint atlasTex() const { return atlas_; }

private:
    void buildAtlas();
    void buildUiTexture();
    void buildCjkTexture();
    void buildCrackTexture();
    int cjkIndex(uint32_t cp) const;
    void flushUi();
    void useUiTex(GLuint tex);
    GLuint progWorld_ = 0, progSky_ = 0, progUi_ = 0, progLine_ = 0;
    GLint wVP_ = -1, wTex_ = -1, wCam_ = -1, wTime_ = -1;
    GLint sInvVP_ = -1, sCam_ = -1, sTime_ = -1, sSpin_ = -1;
    GLint uProj_ = -1, uTex_ = -1;
    GLint lVP_ = -1, lColor_ = -1;
    ChunkGpu chunks_[NCH];
    GLuint atlas_ = 0, uiTex_ = 0, whiteTex_ = 0, cjkTex_ = 0, crackTex_ = 0;
    int cjkCols_ = 16, cjkRows_ = 0;
    GLuint skyVao_ = 0, skyVbo_ = 0, lineVao_ = 0, lineVbo_ = 0, uiVao_ = 0, uiVbo_ = 0;
    GLuint itemVao_ = 0, itemVbo_ = 0;
    GLuint quadVao_ = 0, quadVbo_ = 0, progQuad_ = 0;
    GLint qVP_ = -1, qTex_ = -1;
    std::vector<float> uiVerts_;
    GLuint uiCurTex_ = 0;
    int vw_ = 0, vh_ = 0;
    bool ready_ = false;
};
