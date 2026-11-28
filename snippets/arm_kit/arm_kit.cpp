#include "arm_kit.h"
#include <cmath>
#include <cstring>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979f
#endif

static inline V3 v3k(float a, float b, float c) { V3 v; v.x = a; v.y = b; v.z = c; return v; }
static inline V3 vadd(V3 a, V3 b) { return v3k(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3k(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 vmul(V3 a, float s) { return v3k(a.x * s, a.y * s, a.z * s); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 vcross(V3 a, V3 b) { return v3k(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline V3 vnorm(V3 a) { float l = std::sqrt(vdot(a, a)); if (l < 1e-6f) l = 1e-6f; return vmul(a, 1.0f / l); }

void armKitBuild(const ArmTune& t, V3 eye, V3 fwd, V3 up,
                 float swing, float walkPhase, float walkAmp,
                 std::vector<Vtx>& vb) {
    vb.clear();
    vb.reserve(96);

    V3 right = vnorm(vcross(fwd, up));

    float ang = t.pitchRest - t.pitchSwing * swing;
    V3 D = vnorm(vadd(vadd(vmul(fwd, std::cos(ang)), vmul(up, -0.10f)),
                      vmul(right, -(t.inward - t.inwardSwing * swing))));

    float bob = std::sin(walkPhase * 2.0f) * t.walkBob * walkAmp;
    V3 B = vadd(vadd(vadd(eye, vmul(right, t.baseRight)),
                     vmul(up, -(t.baseDown - bob))),
                vmul(fwd, t.baseFwd + 0.05f * swing));

    V3 U1 = vnorm(vcross(D, up));
    V3 U2 = vnorm(vcross(D, U1));

    V3 push = vadd(vmul(fwd, t.pushFwd * swing), vmul(up, -t.pushUp * swing));

    auto box = [&](float t0, float t1, float hw, float hh, float shadeMul, int tile) {
        V3 c[8];
        float ts[2] = {t0, t1}, xs[2] = {-hw, hw}, ys[2] = {-hh, hh};
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                for (int k = 0; k < 2; ++k) {
                    int n = (i * 4) + (j * 2) + k;
                    c[n] = vadd(vadd(vadd(vadd(B, push), vmul(D, ts[i])), vmul(U1, xs[j])), vmul(U2, ys[k]));
                }
        struct F { int a, b, cc, d; float sh; };
        const F faces[6] = {
            {2, 3, 1, 0, 0.62f},   // 靠近相机的一端（袖口背面）
            {4, 5, 7, 6, 1.00f},   // 远端（拳头正面，最亮）
            {0, 4, 6, 2, 0.92f},   // -侧
            {1, 3, 7, 5, 0.84f},   // +侧
            {0, 1, 5, 4, 0.88f},   // 顶面
            {2, 6, 7, 3, 0.62f},   // 底面
        };
        float tu0 = (float)(tile % 8) / 8.0f + 0.003f, tv0 = (float)(tile / 8) / 8.0f + 0.003f;
        float tu1 = tu0 + 0.119f, tv1 = tv0 + 0.119f;
        float uvs[4][2] = {{tu0, tv1}, {tu1, tv1}, {tu1, tv0}, {tu0, tv0}};
        for (int i = 0; i < 6; ++i) {
            const F& f = faces[i];
            int idx[6] = {f.a, f.b, f.cc, f.a, f.cc, f.d};
            for (int k = 0; k < 6; ++k) {
                V3 q = c[idx[k]];
                Vtx vx;
                vx.x = q.x; vx.y = q.y; vx.z = q.z;
                int uvk = (k == 0 ? 0 : (k == 1 ? 1 : (k == 2 ? 2 : (k == 3 ? 0 : (k == 4 ? 2 : 3)))));
                vx.u = uvs[uvk][0]; vx.v = uvs[uvk][1];
                vx.shade = f.sh * shadeMul;
                vx.emis = 0.0f;
                vb.push_back(vx);
            }
        }
    };

    // 袖口 -> 手腕 -> 手掌，三段首尾相接
    box(t.sleeveT0, t.sleeveT1, t.sleeveHW, t.sleeveHH, t.sleeveShade, t.sleeveTile);
    box(t.wristT0,  t.wristT1,  t.wristHW,  t.wristHH,  t.wristShade,  t.wristTile);
    box(t.palmT0,   t.palmT1,   t.palmHW,   t.palmHH,   t.palmShade,   t.palmTile);
}

void armKitDraw(const ArmTune& t, const M4& vp, V3 eye, V3 fwd, V3 up,
                float swing, float walkPhase, float walkAmp,
                GLuint prog, GLint uVP, GLint uCam, GLint uTime, GLint uTex,
                GLuint atlasTex, GLuint vao, GLuint vbo) {
    std::vector<Vtx> vb;
    armKitBuild(t, eye, fwd, up, swing, walkPhase, walkAmp, vb);

    glUseProgram(prog);
    glUniformMatrix4fv(uVP, 1, GL_FALSE, vp.m);
    glUniform3f(uCam, eye.x, eye.y, eye.z);
    glUniform1f(uTime, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlasTex);
    glUniform1i(uTex, 0);
    glDisable(GL_CULL_FACE);                 // 盒子是开口的，两面都要见
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vb.size() * sizeof(Vtx), vb.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)vb.size());
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}
