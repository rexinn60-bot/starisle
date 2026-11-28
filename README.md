# 星屿 StarIsle

**在一座漂浮于深空的岛上活下去。** 纯 C++ 自研引擎的体素生存游戏，Android 原生（NativeActivity + OpenGL ES 3.0），横屏全屏、完全离线。

<p align="center">
  <img src="shots/intro037.png" width="46%" />
  <img src="shots/neptune_v035.png" width="46%" />
</p>
<p align="center">
  <img src="shots/craft037.png" width="46%" />
  <img src="shots/bag038.png" width="46%" />
</p>

---

## ⚠️ 重要提醒（请先读这一段）

> **这是测试版（v0.3.8），不是成品。它会有 bug，而且会继续变。**

- **会崩、会卡、会画错**：0.3.8 之前就出现过"切后台再回来地面整片消失"这类问题（已修）。同类问题不能保证已经清零，遇到请按下面的方式反馈。
- **存档可能不兼容**：大版本调整方块表 / 存档结构时，旧档可能读不出来。存档在 App 私有目录（`world.sisl`），升级前建议自行备份。
- **只在部分真机上验证过**：渲染路径在 Mesa llvmpipe（桌面 GLES 3.2）与 arm64 真机跑通；Mali / Adreno / 部分定制 ROM 上仍可能出现 shader 精度、全屏黑边、输入延迟等问题。
- **不做热更新**：从 0.3.0 起彻底删除热更新能力，游戏完全离线。新版本必须手动装包覆盖。
- **仅侧载**：debug key 签名，不上架任何商店，不要用于正式发布或商业分发。
- **平衡性与内容都是半成品**：没有昼夜循环、没有敌对生物、没有多存档槽，世界固定一座 64×48×64 的岛。

**反馈 bug 请开 [Issues](https://github.com/rexinn60-bot/starisle/issues)**，附上：机型 + GPU（设置里或 `adb logcat | grep StarIsle`）、versionCode、复现步骤、截图/录屏。崩溃日志里的 `last_error.txt` 也很有用。

---

## 下载与安装

- 最新安装包：[**Releases · v0.3.8 —— 点此下载（1.4 MB）**](https://github.com/rexinn60-bot/starisle/releases/download/v0.3.8/StarIsle.apk)（arm64-v8a，Android 8.0+）
- 全部版本（含每个版本的更新说明与校验值）：[Releases](https://github.com/rexinn60-bot/starisle/releases)
- 仓库内同版本备份：[`dist/StarIsle.apk`](dist/StarIsle.apk)、[`dist/version.json`](dist/version.json)

安装步骤：

1. 下载上面的 APK 到手机；
2. 允许"安装未知来源应用"；
3. 覆盖安装即可，**存档会保留**（同一签名）。

## 玩法

你是被困在一座漂浮于深空的小行星岛上的宇航员，氧气一直在漏。

- **活下来**：真空环境氧气持续下降；站到 **氧气机（O2 GEN）** 8 格内补氧并缓慢回血。氧气归零开始掉血，血量归零死亡，点屏幕在营地复活。
- **挖**：准星对准方块**按住**，硬度不同挖速不同（金属最硬）。挖穿后按材质喷出碎屑，同时掉落一个可拾取的小方块。
- **捡**：走近 1.5 格自动拾取。
- **建**：底部 9 格物品栏选方块，按 **放** 贴在准星指的那个面上，消耗数量。
- **合成**：准星对准**工作台**按 **放** 打开合成表，6 条配方（工作台 / 支柱 / 箱子 / 灯 / 玻璃 / 氧气机），材料不够的条目会变红。
- **箱子**：准星对准箱子按 **放**，箱子与背包同屏，点物品在两边搬运。
- **重力**：0.63G，跳得高、落得慢。

## 操作（触屏）

| 操作 | 手势 |
| --- | --- |
| 移动 | 左下摇杆按住拖动 |
| 转视角 | 右侧空白处滑动（往哪滑往哪转，1:1 跟手无阻尼） |
| 挖 | 右下 **挖** 按住；按住那根手指继续滑动也能转视角，方块照挖 |
| 放 | 右下 **放** |
| 跳 | 右下 **跳** |
| 换方块 | 点底部 9 格物品栏 |
| 背包 | 右上背包按钮；**按住方块拖到下面物品栏** 就绑到那一格，物品栏之间拖动互换 |
| 设置 / 暂停 | 右上齿轮 / 三条杠 |
| 中英切换 | 只在主页面右上角 **中 / EN** |

## 版本进度

| 版本 | versionCode | 内容 |
| --- | --- | --- |
| **0.3.8** | 18 | 背包改成《我的世界》拖拽逻辑（物品跟手指走、松手落在物品栏即绑定、物品栏互换）；背包面板内直接显示 9 格物品栏；**修复切后台回前台地面整片消失**（EGL 上下文回收后旧地块 VAO 编号未清零，现在销毁时全部归零 + `glIsVertexArray` 复核重建） |
| 0.3.7 | 17 | 性能：天空改为在地形之后绘制并开深度比较（被遮挡像素跳过昂贵行星着色器），90 帧软件渲染 12.0s → 9.5s；区块重建每帧上限 3 格；背包不再自动关闭；新增工作台 + 合成表；开场介绍（三句淡入淡出，可跳过） |
| 0.3.6 | 16 | 海王星再放大拉近（半径 360 / 距离 580）；土星挪到另一侧天空，角距约 96°；两星按现实比例（土星半径约海王星 2.4×）；背包/箱子/物品栏改用立体等距方块图标，有才显示、数量 >1 才显示数字 |
| 0.3.5 | 15 | 第一人称手臂收回"只露小手掌"；放置方块下砸动画；海王星拉近；背包 5×3=15 格；箱子方块（放置 + 准星打开，与背包同屏搬运，存档持久化） |
| 0.3.4 | 14 | 三颗星球跟随星空自转；土星环；手臂三盒结构；背包 4×3 + 三种新方块；脚声音量滑杆修复；MC 风方块描边 |
| 0.3.3 | 13 | logo 改为 4 秒、空灵太空旋律、方块掉落实体 + 走近拾取、行星光照与环影重做 |
| 0.3.2 | 12 | 启动 logo、背包、自定义布局（可保存）、中英切换收敛到主页面、程序化音效（AAudio）、设置 4 个滑块 |
| 0.3.1 | 11 | 修复 0.3.0 的黑屏（`android_main` 恢复 `onAppCmd`/`onInputEvent` 注册）+ 初始化失败重试与错误落盘 |
| 0.3.0 | 10 | **彻底移除热更新改为完全离线**；MC 风 UI + 主页面、巨日/海王星/带环土星、修贴墙自动跳、破坏碎屑粒子、9 格物品栏 |
| 0.2.x | 3–9 | 热更新时代：弹窗主动更新 + 多镜像下载器（0.3.0 已整体删除） |

历史细节见 `git log`。

## 技术架构

同一套源码编两个目标：Android 原生库 + 桌面无头预览器（出图/出视频不需要显卡和窗口系统）。

```
src/
  starlib.h        header-only：向量/矩阵、hash 与 noise、5×7 位图字体、触摸事件
  world.h/.cpp     体素世界 64×48×64，16×48×16 分块，面剔除 + 顶点 AO 网格化，
                   Amanatides-Woo 体素射线、地形生成、二进制存档
  renderer.h/.cpp  GLES3 渲染器：天空 dome（程序化星场/星云/海王星/带环土星/太阳）、
                   体素着色器、2D UI 批处理、命中高亮、程序化贴图图集（零外部美术资源）
  game.h/.cpp      物理与 AABB 碰撞、生存数值、挖掘/放置、背包/箱子/合成、HUD、页面状态机
  audio.cpp        全程序化合成（AAudio）：太空旋律 24s 无缝循环、脚步、挖掘、放置、UI
  lang.h           中英双语字符串；cjkfont.h 由 tools/gen_cjk.py 从 Unifont 点阵烘出
desktop/
  idle_main.cpp    无头出图（EGL surfaceless + FBO + 手写 PNG）
  playtest_main.cpp 无头玩法回归测试：合成触摸驱动真实 Game，44 项断言
android/
  cpp/jni_main.cpp NativeActivity + native_app_glue + EGL/GLES3 + 触摸输入 + 上下文丢失恢复
  java/.../MainActivity.java  只做沉浸式全屏、隐藏导航栏与刘海
  build_apk.sh     NDK cmake → ecj → d8 → aapt2 → zipalign → apksigner（无 Gradle）
```

几个取舍：

- **零外部资源**：128×128 图集里 8×8 个 16px tile 全部噪声+渐变程序化生成，UI 字体也是运行时烘的位图纹理。
- **一条 shader 画天空**：全屏三角形里做星场、超大太阳（亮核+暖边+双层日冕）、海王星、带环土星，没有天空盒贴图。
- **天空最后画**：地形先画，天空用 `GL_LEQUAL` 填充未被覆盖的像素，行星着色器只跑可见部分。
- **中文点阵**：`tools/gen_cjk.py` 扫 `src/lang.h` 里的汉字，用 PIL 烘成 16×16 1bit 位图；改文案后必须重跑一次，否则新字是空白。

## 自己编译

依赖：`g++`（C++11）、EGL/GLESv2 头与库、`zlib`；打 APK 另需 NDK r26 与 `aapt2`/`d8`/`apksigner`。

玩法回归测试（不需要 GL）：

```bash
mkdir -p /tmp/pt
g++ -O2 -std=c++11 -Isrc -Dprivate=public \
    src/world.cpp src/renderer.cpp src/game.cpp src/audio.cpp desktop/playtest_main.cpp \
    -o build/starisle_playtest -lEGL -lGLESv2 -lz
./build/starisle_playtest /tmp/pt      # 44 passed, 0 failed
```

无头出图：

```bash
g++ -O2 -std=c++11 -Isrc -Dprivate=public \
    src/world.cpp src/renderer.cpp src/game.cpp src/audio.cpp desktop/idle_main.cpp \
    -o build/starisle_idle -lEGL -lGLESv2 -lz
LIBGL_ALWAYS_SOFTWARE=1 ./build/starisle_idle /tmp/out 30 1280 720
```

打安装包：

```bash
./android/build_apk.sh        # 产物 StarIsle.apk
cp StarIsle.apk dist/StarIsle.apk
```

> 注意：测试与出图的编译命令必须带 `-Dprivate=public`（把 `Game` 的私有成员暴露给测试），并且必须把 `src/audio.cpp` 一起编，否则链接缺符号。

## 已知限制

- 世界固定 64×48×64、单岛，没有无限地形流式加载。
- 存档是整块二进制 dump（约 160 KB），非增量；不支持多存档槽。
- 没有光照传播，只有顶点 AO + 固定方向光；昼夜循环未实现。
- 无生物、无战斗。
- 只支持 arm64-v8a 与 x86_64（后者主要给模拟器）；32 位设备不可装。
- 纯触屏输入，手柄不支持。

## 许可与声明

- 引擎、渲染、玩法、工具链均为本项目自研，不依赖 Unity / Unreal / GLM / SDL。
- 中文字形来自 **GNU Unifont**（GPL v2 + 字体嵌入例外），仅以点阵位图形式烘进 `src/cjkfont.h`。
- 代码仅供学习与个人测试；测试版不提供任何稳定性或数据安全保证。

---

<sub>StarIsle 仍在开发中 · 最新版本 v0.3.8 · 反馈：[Issues](https://github.com/rexinn60-bot/starisle/issues)</sub>
