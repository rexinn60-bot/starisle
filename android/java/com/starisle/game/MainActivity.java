package com.starisle.game;

import android.app.AlertDialog;
import android.app.NativeActivity;
import android.content.DialogInterface;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * 横屏 + 沉浸式全屏 + 隐藏导航栏。渲染全部在 C++ (NativeActivity + GLES3)。
 * Java 侧负责：藏系统 UI、检查 / 下载 / 安装新版 APK（带弹窗、走多镜像，墙内也能更）。
 */
public class MainActivity extends NativeActivity {
    private static final String TAG = "starisle";
    private static final String PREFS = "starisle_update";
    private static final long CHECK_GAP_MS = 20L * 60 * 1000;    // auto check at most every 20 min
    private static final long SNOOZE_MS = 6L * 3600 * 1000;      // "later" hides the prompt for 6 h
    private static final int MIN_APK = 200 * 1024;

    /**
     * 同一份 dist/ 目录的多个入口。raw.githubusercontent 在墙内经常连不上，
     * 所以按顺序挨个试，谁先通就用谁，并把通的那个记下来下次优先用。
     */
    private static final String[] MIRRORS = {
            // ordered by how fast they answered in testing; every entry is verified after download
            // (package name + versionCode), so a mirror that serves a truncated or stale file is
            // simply skipped and the next one is tried.
            "https://ghfast.top/https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/",
            "https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/",
            "https://cdn.jsdelivr.net/gh/rexinn60-bot/starisle@main/dist/",
            "https://fastly.jsdelivr.net/gh/rexinn60-bot/starisle@main/dist/",
            "https://gh-proxy.com/https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/",
            "https://ghproxy.net/https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/",
    };

    /** shown in failure dialogs so the user can grab the package with any browser. */
    private static final String BROWSER_URL =
            "https://gh-proxy.com/https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/StarIsle.apk";

    private final Handler ui = new Handler(Looper.getMainLooper());
    private volatile boolean checking = false;
    private volatile boolean downloading = false;
    private volatile boolean cancelDownload = false;
    private AlertDialog progressDialog = null;
    private AlertDialog promptDialog = null;
    private TextView progressTag = null;
    private ProgressBar progressBar = null;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        w.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            w.setAttributes(lp);
        } else if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams lp = w.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            w.setAttributes(lp);
        }
        hideSystemUi();
        if (savedInstanceState == null) {
            // give the GL surface a moment, then look for a newer build (popup if there is one)
            ui.postDelayed(new Runnable() {
                @Override
                public void run() {
                    autoCheck();
                }
            }, 900);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumeInstall();
    }

    @Override
    protected void onDestroy() {
        dismissDialogs();
        super.onDestroy();
    }

    private void hideSystemUi() {
        Window w = getWindow();
        if (Build.VERSION.SDK_INT >= 30) {
            w.setDecorFitsSystemWindows(false);
            WindowInsetsController c = w.getInsetsController();
            if (c != null) {
                c.hide(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                c.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        } else {
            w.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                            | View.SYSTEM_UI_FLAG_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                            | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                            | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                            | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
    }

    // ---------------------------------------------------------------- version bookkeeping

    private SharedPreferences sp() {
        return getSharedPreferences(PREFS, 0);
    }

    private File apkFile() {
        File dir = new File(getCacheDir(), "updates");
        if (!dir.isDirectory() && !dir.mkdirs()) return null;
        return new File(dir, "StarIsle.apk");
    }

    private int myVersionCode() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionCode;
        } catch (Throwable t) {
            return 0;
        }
    }

    private String myVersionName() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
        } catch (Throwable t) {
            return "v" + myVersionCode();
        }
    }

    private boolean canInstall() {
        if (Build.VERSION.SDK_INT < 26) return true;
        try {
            return getPackageManager().canRequestPackageInstalls();
        } catch (Throwable t) {
            return false;
        }
    }

    // ---------------------------------------------------------------- entry points

    /** cold start: throttled, silent unless there is something to install. */
    private void autoCheck() {
        SharedPreferences p = sp();
        if (System.currentTimeMillis() - p.getLong("last_check", 0) < CHECK_GAP_MS) return;
        startCheck(false);
    }

    /** in-game 检查更新 button, called over JNI from the C++ layer. */
    public void checkUpdateManual() {
        ui.post(new Runnable() {
            @Override
            public void run() {
                startCheck(true);
            }
        });
    }

    /** coming back from the "install unknown apps" screen: finish the install we queued. */
    private void resumeInstall() {
        final SharedPreferences p = sp();
        final int pending = p.getInt("pending_code", 0);
        final File apk = apkFile();
        if (pending <= 0 || apk == null || !apk.isFile() || pending <= myVersionCode()) return;
        if (p.getInt("install_tried", 0) == pending) return;
        if (!canInstall()) return;                 // user never granted; the dialog explains it
        ui.postDelayed(new Runnable() {
            @Override
            public void run() {
                installApk(apk, pending);
            }
        }, 300);
    }

    // ---------------------------------------------------------------- check

    private void startCheck(final boolean manual) {
        if (checking || downloading) return;
        checking = true;
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    SharedPreferences p = sp();
                    int start = p.getInt("mirror", 0);
                    int my = myVersionCode();
                    // ask every mirror and keep the highest versionCode we see: a mirror with a
                    // cached copy can lag a release, and the first one answering is not always the
                    // freshest. stop early as soon as something is newer than what we run.
                    JSONObject bestJ = null;
                    int bestCode = 0, bestUsed = -1;
                    for (int k = 0; k < MIRRORS.length; ++k) {
                        int i = ((start + k) % MIRRORS.length + MIRRORS.length) % MIRRORS.length;
                        String t = httpGet(MIRRORS[i] + "version.json", 3500, 5000);
                        if (t == null || t.indexOf("versionCode") < 0) continue;
                        JSONObject j = null;
                        int code = 0;
                        try { j = new JSONObject(t); code = j.optInt("versionCode", 0); }
                        catch (Throwable ignored) { continue; }
                        // never stop at the first answer: mirror caches lag a release by minutes to
                        // hours (fastly raw keeps 5 min, the CDNs longer), so the newest code any
                        // mirror reports is the one worth offering
                        if (code > bestCode) { bestCode = code; bestJ = j; bestUsed = i; }
                    }
                    if (bestJ == null) {
                        Log.w(TAG, "check: no mirror reachable");
                        if (manual) ui.post(new Runnable() {
                            @Override public void run() { showCheckFailed(); }
                        });
                        return;
                    }
                    p.edit().putInt("mirror", bestUsed)
                            .putLong("last_check", System.currentTimeMillis()).apply();
                    final int code = bestCode;
                    final String name = bestJ.optString("versionName", "");
                    final String notes = bestJ.optString("notes", "");
                    final int used = bestUsed;
                    Log.i(TAG, "check: remote " + code + " local " + my + " via mirror " + used);
                    if (code <= my) {
                        if (manual) ui.post(new Runnable() {
                            @Override public void run() {
                                toast("已是最新版本 " + myVersionName());
                            }
                        });
                        return;
                    }
                    if (!manual && p.getInt("snooze_code", 0) == code
                            && System.currentTimeMillis() < p.getLong("snooze_until", 0)) return;

                    // downloaded in an earlier session? then the prompt is just "install"
                    File apk = apkFile();
                    final boolean have = apk != null && apk.isFile() && apk.length() > MIN_APK
                            && apkOk(apk, code);
                    if (!have && apk != null && apk.exists()) apk.delete();
                    ui.post(new Runnable() {
                        @Override public void run() {
                            showUpdateDialog(code, name, notes, have, used);
                        }
                    });
                } catch (Throwable t) {
                    Log.w(TAG, "check failed: " + t);
                    if (manual) ui.post(new Runnable() {
                        @Override public void run() { showCheckFailed(); }
                    });
                } finally {
                    checking = false;
                }
            }
        }).start();
    }

    // ---------------------------------------------------------------- dialogs

    private AlertDialog.Builder themed() {
        if (Build.VERSION.SDK_INT >= 21)
            return new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert);
        return new AlertDialog.Builder(this);
    }

    private void toast(String s) {
        try {
            android.widget.Toast.makeText(this, s, android.widget.Toast.LENGTH_SHORT).show();
        } catch (Throwable ignored) { }
    }

    private void dismissDialogs() {
        try { if (promptDialog != null) { promptDialog.dismiss(); promptDialog = null; } }
        catch (Throwable ignored) { }
        try { if (progressDialog != null) { progressDialog.dismiss(); progressDialog = null; } }
        catch (Throwable ignored) { }
        progressTag = null;
        progressBar = null;
    }

    private void showUpdateDialog(final int code, final String name, final String notes, final boolean ready, final int mirror) {
        dismissDialogs();
        final String shown = name.length() > 0 ? name : ("v" + code);
        String msg = "当前版本 " + myVersionName() + "  →  新版本 " + shown + "\n\n"
                + (notes.length() > 0 ? notes : "（无更新说明）")
                + "\n\n" + (ready ? "安装包已下载好，点「立即更新」直接安装。"
                : "更新包约 1 MB，点「立即更新」自动下载并安装。");
        AlertDialog.Builder b = themed()
                .setTitle("发现新版本 " + shown)
                .setMessage(msg)
                .setCancelable(true)
                .setPositiveButton(ready ? "立即安装" : "立即更新", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        if (ready) startInstall(code);
                        else startDownload(code, mirror);
                    }
                })
                .setNegativeButton("以后再说", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        sp().edit().putInt("snooze_code", code)
                                .putLong("snooze_until", System.currentTimeMillis() + SNOOZE_MS).apply();
                    }
                });
        promptDialog = b.show();
    }

    private void showCheckFailed() {
        dismissDialogs();
        AlertDialog.Builder b = themed()
                .setTitle("检查更新失败")
                .setMessage("连不上更新服务器（GitHub 在国内常被拦）。\n"
                        + "已尝试：ghfast / GitHub 原始地址 / jsDelivr ×2 / gh-proxy / ghproxy。\n\n"
                        + "可以切到 Wi-Fi 或换个网络再试，也可以让浏览器直接下载：\n"
                        + BROWSER_URL)
                .setPositiveButton("重试", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { startCheck(true); }
                })
                .setNeutralButton("浏览器下载", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { openUrl(BROWSER_URL); }
                })
                .setNegativeButton("关闭", null);
        promptDialog = b.show();
    }

    private void showProgress() {
        dismissDialogs();
        LinearLayout ll = new LinearLayout(this);
        ll.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) (20 * getResources().getDisplayMetrics().density);
        ll.setPadding(pad, pad / 2, pad, pad / 2);
        TextView tv = new TextView(this);
        tv.setText("正在下载更新包 0%");
        ProgressBar pb = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        pb.setMax(100);
        pb.setProgress(0);
        ll.addView(tv);
        ll.addView(pb);
        progressTag = tv;
        progressBar = pb;
        AlertDialog.Builder b = themed().setTitle("更新中")
                .setView(ll)
                .setCancelable(false)
                .setNegativeButton("取消", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { cancelDownload = true; }
                });
        progressDialog = b.show();
    }

    private void showDownloadFailed() {
        dismissDialogs();
        AlertDialog.Builder b = themed()
                .setTitle("下载失败")
                .setMessage("所有镜像都没下完更新包（多半是网络受限）。\n"
                        + "换个网络再试一次，或者用浏览器直接下：\n" + BROWSER_URL)
                .setPositiveButton("重试", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { startCheck(true); }
                })
                .setNeutralButton("浏览器下载", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { openUrl(BROWSER_URL); }
                })
                .setNegativeButton("关闭", null);
        promptDialog = b.show();
    }

    private void openUrl(String url) {
        try {
            startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
        } catch (Throwable t) {
            Log.w(TAG, "open url failed: " + t);
        }
    }

    // ---------------------------------------------------------------- download

    private void startDownload(final int code, final int mirror) {
        if (downloading) return;
        downloading = true;
        cancelDownload = false;
        showProgress();
        new Thread(new Runnable() {
            @Override
            public void run() {
                final File out = apkFile();
                boolean ok = false;
                int usedMirror = -1;
                if (out != null) {
                    int start = mirror >= 0 ? mirror : sp().getInt("mirror", 0);
                    for (int k = 0; k < MIRRORS.length && !ok; ++k) {
                        if (cancelDownload) break;
                        int i = ((start + k) % MIRRORS.length + MIRRORS.length) % MIRRORS.length;
                        ok = download(MIRRORS[i] + "StarIsle.apk", out, code);
                        if (ok) usedMirror = i;
                        else Log.w(TAG, "mirror " + i + " failed");
                    }
                }
                downloading = false;
                final boolean fok = ok;
                final int fm = usedMirror;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        dismissDialogs();
                        if (fok) {
                            sp().edit().putInt("mirror", fm).putInt("pending_code", code)
                                    .putInt("install_tried", 0).apply();
                            startInstall(code);
                        } else if (!cancelDownload) {
                            showDownloadFailed();
                        }
                    }
                });
            }
        }).start();
    }

    // ---------------------------------------------------------------- install

    private void startInstall(int code) {
        File apk = apkFile();
        if (apk == null || !apk.isFile() || apk.length() < MIN_APK || !apkOk(apk, code)) {
            showDownloadFailed();
            return;
        }
        if (canInstall()) installApk(apk, code);
        else askInstallPermission();
    }

    private void askInstallPermission() {
        AlertDialog.Builder b = themed()
                .setTitle("还差一步：允许安装")
                .setMessage("系统需要你允许「星屿」安装应用，才能装上这个更新包。\n"
                        + "点「去允许」打开开关，返回后会自动继续安装。")
                .setPositiveButton("去允许", new DialogInterface.OnClickListener() {
                    @Override public void onClick(DialogInterface d, int w) { openUnknownSources(); }
                })
                .setNegativeButton("取消", null);
        promptDialog = b.show();
    }

    private void openUnknownSources() {
        try {
            Intent i = new Intent(android.provider.Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + getPackageName()));
            startActivity(i);
        } catch (Throwable t) {
            Log.w(TAG, "settings intent failed: " + t);
        }
    }

    private void installApk(File apk, int code) {
        try {
            sp().edit().putInt("install_tried", code).apply();
            Uri u = new Uri.Builder().scheme("content")
                    .authority(getPackageName() + ".apk")
                    .appendPath(apk.getName()).build();
            Intent i = new Intent(Intent.ACTION_VIEW);
            i.setDataAndType(u, "application/vnd.android.package-archive");
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        } catch (Throwable t) {
            Log.w(TAG, "install intent failed: " + t);
            showDownloadFailed();
        }
    }

    // ---------------------------------------------------------------- network helpers

    private String httpGet(String url, int connectMs, int readMs) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(connectMs);
            c.setReadTimeout(readMs);
            c.setInstanceFollowRedirects(true);
            c.setRequestProperty("Cache-Control", "no-cache");
            c.setRequestProperty("User-Agent", "StarIsle-Updater");
            if (c.getResponseCode() != 200) return null;
            InputStream in = c.getInputStream();
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            in.close();
            return new String(bo.toByteArray(), "UTF-8");
        } catch (Throwable t) {
            return null;
        } finally {
            if (c != null) c.disconnect();
        }
    }

    /** downloads to a temp file, checks the package, then swaps it in. */
    private boolean download(String url, File out, final int wantCode) {
        HttpURLConnection c = null;
        FileOutputStream fo = null;
        File tmp = new File(out.getParentFile(), "StarIsle.tmp");
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(8000);
            c.setReadTimeout(15000);
            c.setInstanceFollowRedirects(true);
            c.setRequestProperty("User-Agent", "StarIsle-Updater");
            if (c.getResponseCode() != 200) return false;
            long total = c.getContentLength();
            InputStream in = c.getInputStream();
            fo = new FileOutputStream(tmp);
            byte[] buf = new byte[8192];
            long got = 0;
            int n;
            while ((n = in.read(buf)) > 0) {
                if (cancelDownload) throw new RuntimeException("cancelled");
                fo.write(buf, 0, n);
                got += n;
                if (total > 0) {
                    final int pct = (int) (got * 100 / total);
                    ui.post(new Runnable() {
                        @Override public void run() {
                            if (progressTag != null) progressTag.setText("正在下载更新包 " + pct + "%");
                            if (progressBar != null) progressBar.setProgress(pct);
                        }
                    });
                }
            }
            fo.flush();
            fo.close();
            fo = null;
            in.close();
            if (got < MIN_APK) { tmp.delete(); return false; }
            if (total > 0 && got < total) {                     // truncated body: proxy cut it short
                Log.w(TAG, "short read " + got + "/" + total);
                tmp.delete();
                return false;
            }
            if (!apkOk(tmp, wantCode)) { Log.w(TAG, "mirror served a wrong/old apk"); tmp.delete(); return false; }
            if (out.exists() && !out.delete()) return false;
            return tmp.renameTo(out);
        } catch (Throwable t) {
            if (tmp.exists()) tmp.delete();
            return false;
        } finally {
            if (c != null) c.disconnect();
            if (fo != null) try { fo.close(); } catch (Throwable ignored) { }
        }
    }

    /** the downloaded file must really be our own package and at least the version we expect. */
    private boolean apkOk(File f, int wantCode) {
        try {
            PackageInfo pi = getPackageManager().getPackageArchiveInfo(f.getAbsolutePath(), 0);
            if (pi == null || !getPackageName().equals(pi.packageName)) return false;
            int vc = Build.VERSION.SDK_INT >= 28 ? (int) pi.getLongVersionCode() : pi.versionCode;
            return vc >= wantCode;
        } catch (Throwable t) {
            return false;
        }
    }
}
