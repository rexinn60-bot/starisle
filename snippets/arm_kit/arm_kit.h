// ============================================================
//  StarIsle 第一人称手臂 — 独立文件组合（可直接放进工程调大小）
//
//  组成：
//    arm_kit.h   这个头文件：ArmTune（所有可调尺寸）+ 两个函数声明
//    arm_kit.cpp 实现：按 ArmTune 生成盒子几何 + 用世界着色器画出来
//
//  怎么接进工程（替换掉 src/renderer.cpp 里的 Renderer::drawArm）：
//      #include "arm_kit.h"
//      void Renderer::drawArm(const M4& vp, V3 eye, V3 fwd, V3 up, float swing, float walkPhase, float walkAmp) {
//          if (!itemVao_) { ...建 VAO/VBO，和原来一样... }
//          armKitDraw(armTune_, vp, eye, fwd, up, swing, walkPhase, walkAmp,
//                     progWorld_, wVP_, wCam_, wTime_, wTex_,
//                     atlas_, itemVao_, itemVbo_);
//      }
//  然后在 Renderer 里加一个成员： ArmTune armTune_ = armTuneDefault();
//  想调大小就改 armTuneDefault() 里的数（或者运行时改 armTune_ 的字段，热调）。
// ============================================================
#ifndef STARISLE_ARM_KIT_H
#define STARISLE_ARM_KIT_H

#include "world.h"      // Vtx
#include "starlib.h"    // V3 / M4
#include <GLES3/gl3.h>  // GLuint / GLint
#include <vector>

// ---- 全部可调项 ------------------------------------------------------------
struct ArmTune {
    // 基座位置：手臂从眼睛出发，往右、往下、往前各推多少（单位=方块/米）
    float baseRight = 0.40f;   // 越大越靠屏幕右边缘；越小越往中间
    float baseDown  = 0.30f;   // 越大越被压到屏幕下边，露出来的手掌越少（"往后拉"调这个）
    float baseFwd   = 0.32f;   // 越大离相机越远，整体变小（"看起来小一号"调这个）

    // 朝向：相对视线的俯角、内收量
    float pitchRest = 0.30f;   // 静止时手臂往下垂的角度
    float pitchSwing = 0.14f;  // 挥动时抬头多少（每 1.0 swing）
    float inward    = 0.70f;   // 手臂往内侧收多少，越小越贴屏幕中间
    float inwardSwing = 0.12f; // 挥动时内收减少量

    // 挥动时整条手臂往前推
    float pushFwd = 0.09f;
    float pushUp  = 0.02f;

    // 三段盒体：沿手臂方向的起止距离 + 半宽 hw + 半高 hh + 亮度 + 贴图 tile
    //      box[t0 .. t1]，横截面 2*hw × 2*hh
    float sleeveT0 = 0.000f, sleeveT1 = 0.028f, sleeveHW = 0.030f, sleeveHH = 0.033f;
    float sleeveShade = 0.96f;  int sleeveTile = 18;   // 袖口（天蓝）

    float wristT0 = 0.026f, wristT1 = 0.078f, wristHW = 0.026f, wristHH = 0.029f;
    float wristShade = 0.94f;   int wristTile = 16;    // 手腕（肤色）

    float palmT0 = 0.074f, palmT1 = 0.140f, palmHW = 0.033f, palmHH = 0.037f;
    float palmShade = 1.00f;    int palmTile = 17;     // 手掌（带指节）

    // 走路晃动幅度
    float walkBob = 0.012f;    // 上下晃动（米）
};

inline ArmTune armTuneDefault() { return ArmTune(); }

// 只生成几何（8 个 float/顶点：pos3 + uv2 + shade + emis），方便你自己预览/打印
void armKitBuild(const ArmTune& t, V3 eye, V3 fwd, V3 up,
                 float swing, float walkPhase, float walkAmp,
                 std::vector<Vtx>& out);

// 生成 + 上传 + 画出来（用工程里的世界着色器，贴图用 atlas）
void armKitDraw(const ArmTune& t, const M4& vp, V3 eye, V3 fwd, V3 up,
                float swing, float walkPhase, float walkAmp,
                GLuint prog, GLint uVP, GLint uCam, GLint uTime, GLint uTex,
                GLuint atlasTex, GLuint vao, GLuint vbo);

#endif
