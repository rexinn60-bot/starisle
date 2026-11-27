# 星屿 StarIsle — 太空漂浮岛生存方块

横屏 3D、沉浸式全屏、隐藏导航栏的体素生存小游戏。**引擎、渲染、玩法、关卡编辑器全部是自己写的 C++**，不依赖 Unity/Unreal、不依赖 GLM/SDL/Assimp，只有系统给出的 EGL + OpenGL ES 3.0。

APK 就在这个目录：`StarIsle.apk`（arm64-v8a + x86_64，已签名，可直接安装）。演示视频：`starisle_tour.mp4`。

---

## 玩法

你是被困在一座漂浮在深空的小行星岛上的宇航员，氧气会一直漏。

- **活下来**：真空环境下氧气持续下降，站到 **氧气机（O2 GEN）** 8 格范围内能补氧、并缓慢回血；氧气归零后开始掉血，血量归零就是死亡，点一下屏幕复活在营地。
- **挖矿**：对着方块**按住不动**，准星下的方块会被挖穿（不同方块硬度不同，金属最硬），挖掉的方块进背包。
- **建造**：底部热键栏选方块，按 **PLACE** 放在准星指的面上；方块会消耗背包数量。
- **负重**：低重力 0.63G，跳得比地球上高很多，也摔得慢一点。
- **编辑器**：右上角 **EDIT** 进入 C++ 关卡编辑器，飞行模式自由移动，UP/DOWN 升降，PLACE 放方块，SAVE/LOAD 存档（`world.sisl`），NEW 随机生成一座新岛。

## 操作（手机触屏）

| 操作 | 手势 |
| --- | --- |
| 移动 | 左下区域按下并拖动（虚拟摇杆） |
| 转视角 | 右侧空白处滑动（往哪边滑就往哪边转） |
| 挖方块 | 右下 **MINE** 按钮按住；也可以准星对准后在右侧按住不动 |
| 放方块 | 右下 **PLACE** 按钮 |
| 跳跃 | 右下 **JUMP** 按钮 |
| 换方块 | 点底部热键栏格子 |
| 中英切换 | 右上角 **中 / EN** 按钮（选择写进 prefs.txt，下次启动保持） |
| 编辑器 | 右上 EDIT / EXIT |

挖掘时方块表面会逐渐变黑、长出裂纹，同时方块上方（和准星下方）各有一根进度条，进度条满即碎。

## 双语像素字体

中文用的是 **GNU Unifont 16×16 点阵**：`tools/gen_cjk.py` 从 `src/lang.h` 里扫出全部用到的汉字，用 PIL 把每个字烘成 16×16 的 1bit 位图，生成 `src/cjkfont.h`（约 12KB，99 个汉字）。运行时 `Renderer::buildCjkTexture()` 把这堆位图拼成一张纹理，`uiTextAuto()` 按 UTF-8 逐字判断走 5×7 ASCII 图集还是中文图集，所以中英可以混排（"重力 0.63G   温度 -141C   真空"）。改文案后重跑一次 `python3 tools/gen_cjk.py` 即可。

## 技术架构（全 C++，双入口）

同一套源码编译成两个目标：Android 原生库、桌面无头预览器（用来出图/出视频，不需要显卡和窗口系统）。

```
src/
  starlib.h        header-only 基础设施：向量/矩阵数学、hash 与 noise、5x7 位图字体、触摸事件
  world.h/.cpp     体素世界：64×48×64 方块、16×48×16 分块、面剔除 + 顶点 AO 网格化、
                   Amanatides-Woo 体素射线、地形生成、二进制存档
  renderer.h/.cpp  GLES3 渲染器：天空 dome（程序化星场/星云/带环行星/太阳）、
                   体素着色器、2D UI 批处理、命中面高亮、程序化贴图图集（无外部美术资源）
  game.h/.cpp      玩家物理与 AABB 碰撞、生存数值、挖掘/放置、C++ 关卡编辑器、HUD
desktop/
  preview_main.cpp EGL surfaceless + FBO + 手写 PNG 编码，脚本化相机，输出帧序列
  playtest_main.cpp 无头玩法回归测试：用合成触摸驱动真实的 Game，12 项断言
android/
  cpp/jni_main.cpp NativeActivity + native_app_glue + EGL/GLES3 + 触摸输入
  cpp/CMakeLists.txt
  java/.../MainActivity.java 只做一件事：沉浸式全屏、隐藏导航栏与刘海
  AndroidManifest.xml 横屏 sensorLandscape、无标题栏、全屏
  build_apk.sh        NDK cmake → 编译 Java(ecj) → d8 → aapt2 → 打包 → zipalign → apksigner
```

几个实现上的取舍：

- **无外部美术资源**：128×128 图集里 8×8 个 16px tile（月壤、岩石、冰、晶体、金属、玻璃、氧气机、灯、支柱）全部用噪声+渐变程序化生成；UI 字体也是运行时烘的一张 5×7 位图字体纹理。
- **网格化**：每个 chunk 只发可见面，并按邻接方块算顶点 AO，所以台阶、坑洞自带阴影层次；改一个方块只重建它所在和相邻的 chunk。
- **一条 shader 画天空**：全屏三角形里用方向向量做星场、星云、行星环和太阳，没有天空盒贴图。
- **编辑器是引擎的一部分**：`Game::editor` 直接复用同一套世界/渲染/输入，飞行相机 + 存档读写，不是外挂工具。

## 自己编译

### 桌面预览（Linux，无窗口）

```bash
g++ -O2 -std=c++11 -Isrc src/world.cpp src/renderer.cpp src/game.cpp desktop/preview_main.cpp \
    -o build/starisle_preview -lEGL -lGLESv2 -lz
LIBGL_ALWAYS_SOFTWARE=1 ./build/starisle_preview ./out 0 1280 720
# 帧写到 out/frames/{orbit,camp,editor}_NNN.png，场景顺序：环绕 → 营地 → 编辑器
```

玩法回归测试（不需要 GL）：

```bash
g++ -O2 -std=c++11 -Isrc src/world.cpp src/renderer.cpp src/game.cpp desktop/playtest_main.cpp \
    -o build/starisle_playtest -lEGL -lGLESv2
./build/starisle_playtest /tmp   # 12 passed, 0 failed
```

### 打 APK

```bash
./android/build_apk.sh          # 产物：StarIsle.apk
```

脚本用 NDK 26 编 arm64-v8a 与 x86_64 两份 `libstarisle.so`，Java 只有 `MainActivity.java` 一个文件（无 Gradle、无 AndroidX）。签名用的是生成的 `android/debug.keystore`（debug key，仅供侧载）。

## 当前版本（v0.1，轻量版）

已做：地形生成（主岛/陨石坑/卫星岛/晶体尖塔）、营地平台、挖掘与放置、氧气/血量、低重力跳跃、C++ 编辑器与存档、程序化贴图与天空、HUD 与触屏布局、沉浸式横屏。

还没做（下一步可加）：音效与音乐、合成/配方、夜间与危险生物、多存档槽、光照传播（现在只有 AO + 方向光）、可视化调试面板、手柄支持。

## 已知限制

- 真机只验证到"能启动"这一层（首帧崩过一次 `ANativeActivity_onCreate` 未导出，已修复）；渲染路径在 Mesa llvmpipe 的 GLES 3.2 上验证过，Mali/Adreno 上若出现 shader 精度问题，优先检查 `renderer.cpp` 里的 `precision` 声明。
- 画面铺满依赖 `setDecorFitsSystemWindows(false)` + 每帧查询 EGL surface 尺寸重设 viewport；个别 ROM 上若仍留黑边，可能是厂商强制给窗口加了遮罩，需要额外适配。
- 世界固定 64×48×64、单岛，没有无限地形流式加载。
- 存档是整块二进制 dump（160 KB 级别），不是增量存档。

## 手感 / Feel（v0.2.3）

- 视角：1:1 跟手，拖多少转多少，无阻尼、无追帧；pitch 钳制 ±79°。
- 移动：左下圆形自由摇杆，任意方向、模拟量（带 13% 死区和一点缓动），相机相对行走。
- 走路镜头：脚步相位驱动的轻微上下起伏 + 左右摆，幅度随速度；静止时只剩极轻呼吸摆动。
- 自动上台阶：一格高（≤1.06 方块）的台阶直接迈上去，不需要按跳跃；镜头抬升有 0.1 s 缓冲。
- 挖掘 / 放置：只走右侧按钮，按住可持续；一根手指按住按钮、另一根手指同时拖动转视角。
- 反馈：Minecraft 风格像素破坏贴图（16×16、十阶段）+ 整块 12 边线框，无进度条；按钮按下有高亮。
- 天空：一颗巨大的海王星（湍流纬向条带、大暗斑、甲烷卷云、极冠、环影与大气光晕），星野缓慢自转。
- HUD：生命值左侧是氧/血条与重力读数，环境读数挪到下方；左上加了半透明仪表卡片保证亮天空下可读。
- 存档：无编辑模式，每 15 s 静默自动存档。

## 自动更新 / Auto update

- 客户端启动与回到前台时拉取 `dist/version.json`（3 小时内不重复拉取）。
- `versionCode` 比本机大就下载 APK 到缓存目录，再通过自带的 `ApkProvider`（content://）交给系统安装器。
- 首次安装会引导开启「安装未知应用」权限，授权后回到前台自动继续安装。
- 仓库：<https://github.com/rexinn60-bot/starisle>，发版流程见 `dist/README.md`。
