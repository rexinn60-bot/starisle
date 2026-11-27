# StarIsle / 星屿 — 安装包分发目录

- `StarIsle.apk`：最新安装包（arm64，Android 8.0+，横屏全屏）。
- `version.json`：版本说明，**仅供人工查看 / 网页展示**。客户端已不再读取它 —— 0.3.x 起游戏完全离线，不做任何热更新。

## 安装

下载 `StarIsle.apk` 直接装（需要允许「安装未知来源应用」）。覆盖安装会保留存档（`world.sisl` 在 App 私有目录）。

## 发版流程（手动）

1. 改 `android/AndroidManifest.xml` 的 `versionCode` / `versionName`
2. `./android/build_apk.sh`
3. `cp StarIsle.apk dist/StarIsle.apk`，顺手更新本目录 `version.json` 的说明
4. `git add -A && git commit -m "..." && git push origin master:main`
