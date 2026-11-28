# arm_kit —— 第一人称手臂（可调大小）

两个文件，放进工程就能用：

- `arm_kit.h`：`ArmTune` 结构体（所有尺寸都在这里）+ 两个函数声明
- `arm_kit.cpp`：几何生成 + 用世界着色器绘制

## 接进工程

在 `src/renderer.h` 里加成员和 include：

```cpp
#include "arm_kit.h"
// public/private 均可
ArmTune armTune_ = armTuneDefault();
```

在 `src/renderer.cpp` 里把 `Renderer::drawArm` 换成：

```cpp
void Renderer::drawArm(const M4& vp, V3 eye, V3 fwd, V3 up, float swing, float walkPhase, float walkAmp) {
    if (!itemVao_) { /* 建 VAO/VBO，和原来一样 */ }
    armKitDraw(armTune_, vp, eye, fwd, up, swing, walkPhase, walkAmp,
               progWorld_, wVP_, wCam_, wTime_, wTex_, atlas_, itemVao_, itemVbo_);
}
```

编译时把 `snippets/arm_kit/arm_kit.cpp` 一起加进源文件列表，`-Isnippets/arm_kit`。

## 调大小（都是 ArmTune 的字段，默认值 = 0.3.5 现在这版）

| 想要的效果 | 改哪个 | 往哪边改 |
|---|---|---|
| 整只手更小 | `baseFwd` | 加大（离相机更远）；袖/腕/掌的 `*HW/*HH` 也一起缩 |
| 只露一点点手掌 | `baseDown` | 加大（往屏幕下边压） |
| 往屏幕右边靠 / 往中间 | `baseRight` | 加 / 减 |
| 手掌更扁更细 | `palmHW` / `palmHH` | 减 |
| 手指那段更长 | `palmT1` | 加（注意 `wristT1` 要跟着让开） |
| 袖口别露出来 | `sleeveT1`、`sleeveHW` | 缩到 0.02 / 0.026 左右 |
| 手臂抬得更高 | `pitchRest` | 加大 |
| 挥动时手往外甩更多 | `pushFwd` | 加大 |
| 走路晃得更明显 | `walkBob` | 加大 |

`armKitBuild()` 只出几何，想自己画/自己预览可以直接拿顶点；`armKitDraw()` 一站式出图。
