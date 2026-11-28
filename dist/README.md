# StarIsle / 星屿 — 安装包分发目录

> **测试版（v0.3.8）。** 自研引擎、半成品内容，会有 bug；debug key 签名，仅供个人侧载测试，不上架、不用于正式发布。

- `StarIsle.apk`：最新安装包（arm64-v8a，Android 8.0+，约 1.4 MB，可覆盖安装）。
- `version.json`：版本说明，**仅供人工查看 / 网页展示**。客户端已不读取它 —— 0.3.0 起游戏完全离线，不做任何热更新。

## 安装

1. 下载 `StarIsle.apk`；
2. 允许「安装未知来源应用」；
3. 直接覆盖安装，同为 debug key 签名，**存档保留**（`world.sisl` 在 App 私有目录）。

升级前建议备份存档，Android 11+ 可用：

```bash
adb shell run-as com.starisle.game cp files/world.sisl files/world.bak
```

（包名以 `android/AndroidManifest.xml` 实际填写为准）

## 已知风险（测试版）

- 切后台 / 锁屏 / 分屏后回前台，个别机型仍可能出现画面异常（0.3.8 已修主要路径）。
- 部分 Mali / Adreno 驱动上可能出现 shader 精度差异、黑边、掉帧。
- 大版本迭代时存档结构可能变化，旧档有读不出来的可能。
- 无昼夜循环、无生物，世界固定单岛 64×48×64。

遇到问题请带「机型 + GPU + versionCode + 复现步骤」到
<https://github.com/rexinn60-bot/starisle/issues> 反馈。

## 发版流程（手动）

1. 改 `android/AndroidManifest.xml` 的 `versionCode` / `versionName`，以及 `src/game.cpp` 三处 `STARISLE  vX.Y.Z`
2. `./android/build_apk.sh`
3. `cp StarIsle.apk dist/StarIsle.apk`，顺手更新本目录 `version.json` 与根 `README.md` 的版本表
4. `git add -A && git commit -m "vX.Y.Z: ..." && git push origin master:main`
