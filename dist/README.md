# StarIsle — 分发目录

- `StarIsle.apk`：Android 安装包（minSdk 26，arm64-v8a / x86_64）
- `version.json`：客户端热更新清单，App 启动时拉取

## 发布新版本（自动更新走这一套）

1. 把新 APK 覆盖到 `dist/StarIsle.apk`
2. 改 `dist/version.json`：`versionCode` 必须比上一版大，`apkUrl` 指向 raw 地址
3. push 到 `main` 分支

客户端在启动 / 回到前台时拉取 `version.json`（3 小时内不重复拉），发现 `versionCode` 更大就下载 APK 并调起系统安装器；同一份 debug keystore 签名，覆盖安装即可保留存档（存档在应用私有目录）。
