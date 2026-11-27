# 星屿 StarIsle — 太空漂浮岛生存方块

横屏 3D、沉浸式全屏、隐藏导航栏的体素生存小游戏。**引擎、渲染、玩法、关卡编辑器全部是自己写的 C++**，不依赖 Unity/Unreal、不依赖 GLM/SDL/Assimp，只有系统给出的 EGL + OpenGL ES 3.0。

APK 就在这个目录：`StarIsle.apk`（arm64-v8a + x86_64，已签名，可直接安装）。**v0.3.4 起完全离线，不做热更新**，新版本手动装包。

---

## 玩法

你是被困在一座漂浮在深空的小行星岛上的宇航员，氧气会一直漏。

- **活下来**：真空环境下氧气持续下降，站到 **氧气机（O2 GEN）** 8 格范围内能补氧、并缓慢回血；氧气归零后开始掉血，血量归零就是死亡，点一下屏幕复活在营地。
- **挖矿**：对着方块**按住不动**，准星下的方块会被挖穿（不同方块硬度不同，金属最硬），挖掉的方块进背包。
- **建造**：底部 9 格热键栏选方块，按 **放** 放在准星指的面上；方块会消耗背包数量。
- **负重**：低重力 0.63G，跳得比地球上高很多，也摔得慢一点。

## 操作（手机触屏）

| 操作 | 手势 |
| --- | --- |
| 移动 | 左下摇杆按下并拖动 |
| 转视角 | 右侧空白处滑动（往哪边滑就往哪边转） |
| 挖方块 | 右下 **挖** 按住；按住那根手指还能继续滑动转视角，方块照常被挖 |
| 放方块 | 右下 **放** |
| 跳跃 | 右下 **跳** |
| 换方块 | 点底部 9 格热键栏 |
| 设置 / 暂停 | 右上齿轮 / 三条杠 |
| 背包 | 右上角背包按钮，点方块放进当前格 |
| 中英切换 | 只在主页面右上角 **中 / EN**（写进 prefs.txt） |

挖掘时方块表面会逐渐变黑、长出裂纹；碎掉的一瞬间会按方块材质喷出碎屑粒子（岩石灰紫、月壤灰白、冰蓝、金属银、晶体青……）。

## 双语像素字体

中文用的是 **GNU Unifont 16×16 点阵**：`tools/gen_cjk.py` 从 `src/lang.h` 里扫出全部用到的汉字，用 PIL 把每个字烘成 16×16 的 1bit 位图，生成 `src/cjkfont.h`（约 13KB，127 个汉字）。运行时 `Renderer::buildCjkTexture()` 把这堆位图拼成一张纹理，`uiTextAuto()` 按 UTF-8 逐字判断走 5×7 ASCII 图集还是中文图集，所以中英可以混排（"重力 0.63G   温度 -141C   真空"）。改文案后重跑一次 `python3 tools/gen_cjk.py` 即可。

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
- **一条 shader 画天空**：全屏三角形里用方向向量做星场、超大太阳（亮核+暖边+两层日冕）、海王星、带环土星，没有天空盒贴图。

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
./build/starisle_playtest /tmp   # 27 passed, 0 failed
```

### 打 APK

```bash
./android/build_apk.sh          # 产物：StarIsle.apk
```

脚本用 NDK 26 编 arm64-v8a 与 x86_64 两份 `libstarisle.so`，Java 只有 `MainActivity.java` 一个文件（无 Gradle、无 AndroidX）。签名用的是生成的 `android/debug.keystore`（debug key，仅供侧载）。

## 当前版本（v0.3.4）

已做：地形生成（主岛/陨石坑/卫星岛/晶体尖塔）、营地平台、挖掘与放置、破碎屑粒子、氧气/血量、低重力跳跃、存档读写、程序化贴图与天空、主页面/存档/设置、MC 风 UI、9 格物品栏、沉浸式横屏。

还没做（下一步可加）：音效与音乐、合成/配方、夜间与危险生物、多存档槽、光照传播（现在只有 AO + 方向光）、手柄支持。

## 已知限制

- 真机只验证到"能启动"这一层（首帧崩过一次 `ANativeActivity_onCreate` 未导出，已修复）；渲染路径在 Mesa llvmpipe 的 GLES 3.2 上验证过，Mali/Adreno 上若出现 shader 精度问题，优先检查 `renderer.cpp` 里的 `precision` 声明。
- 画面铺满依赖 `setDecorFitsSystemWindows(false)` + 每帧查询 EGL surface 尺寸重设 viewport；个别 ROM 上若仍留黑边，可能是厂商强制给窗口加了遮罩，需要额外适配。
- 世界固定 64×48×64、单岛，没有无限地形流式加载。
- 存档是整块二进制 dump（160 KB 级别），不是增量存档。

## 手感 / Feel（v0.3.4）

- 视角：1:1 跟手，无阻尼；灵敏度可在设置面板里 0.4×–2.2× 调节（会存盘）。
- 多指：任意一根不在按钮上的手指都能转视角；按住「挖 / 放」的手指点住后**继续滑动**也会转视角，并且方块照常被挖。
- 输入健壮性：收到系统 `ACTION_CANCEL` 会清空所有指针状态；迟到的指针会被自动接管，不会再出现"手指还在屏上但相机不动"。
- 镜头：俯视到 ±83° 都用同一套正交基，低头看地面时视野不会横过来（无 roll）。
- 碰撞：逐轴 0.3 方块子步进，快速下落也不会穿过一格地板；水平被挡时沿墙滑行，一格台阶自动迈上去；贴着两块方块侧身滑过不会再被弹上去一格。
- 静止：站着不动时镜头完全锁死（每帧检查脚下方格是否支撑，不再自己往下沉 0.02 又被弹回来）。
- 移动：左下圆形自由摇杆（死区 13%，抓取半径收到盘面 1.04 倍，避免误抢镜头拖拽）。
- 反馈：Minecraft 像素破坏贴图 + 整块 12 边线框，按钮按下有高亮。
- 天空：超大太阳（比从前大 24%，亮白核心 + 暖色边缘 + 日冕），海王星（纬向条带、大暗斑、甲烷卷云、大气光晕），带环土星（卡西尼环缝）。
- 手臂：第一人称袖子+手，挖方块时挥动；
- 掉落：方块被挖掉后变成地上的小方块，翻滚落地，走近 1.5 m 自动拾取。
- 声音：全部程序化合成（AAudio 输出），太空旋律（A 小调钟音 + 低音持续音，24 s 无缝循环），脚步走约 1 m 响一次，走音与挖/放/按钮各自独立音量。
- 自定义布局：设置 → 自定义布局，拖摇杆/跳/挖/放/背包，保存后写进 prefs.txt，下次启动照旧。
- 启动：logo 淡入 → 停 → 淡出 → 主页面，点屏幕可跳过。
- 存档：每 15 s 静默自动存档；主页面「继续游戏」读档、「存档」面板可保存/读取/开新岛。
- UI：MC 风灰面板 + 斜角高光 + 白字黑投影，暖色/冷色不再发光。
