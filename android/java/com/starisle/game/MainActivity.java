package com.starisle.game;

import android.app.NativeActivity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * 横屏 + 沉浸式全屏 + 隐藏导航栏。渲染全部在 C++ (NativeActivity + GLES3)。
 * Java 侧只做三件事：藏系统 UI、拉取更新清单、把新版 APK 丢给系统安装器。
 */
public class MainActivity extends NativeActivity {
    private static final String TAG = "starisle";
    // 更新清单放在仓库里：改版本 = 换 dist/ 下的 APK 再改这份 json
    private static final String MANIFEST_URL =
            "https://raw.githubusercontent.com/rexinn60-bot/starisle/main/dist/version.json";
    private static final String PREFS = "starisle_update";
    private static final long CHECK_GAP_MS = 3L * 3600 * 1000;

    private boolean checking = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Window w = getWindow();
        w.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        w.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= 30) {
            // let the GL surface cover the whole panel, notch included (no black borders)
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
        if (savedInstanceState == null) checkUpdate(false);
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) hideSystemUi();
    }

    @Override
    protected void onResume() {
        super.onResume();
        // coming back from "install unknown apps" settings: finish the install that was waiting
        checkUpdate(true);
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

    // ---------------------------------------------------------------- auto update

    /** onlyIfPending: don't hit the network, just install an APK that is already downloaded. */
    private void checkUpdate(final boolean onlyIfPending) {
        if (checking) return;
        final SharedPreferences sp = getSharedPreferences(PREFS, 0);
        final File dir = new File(getCacheDir(), "updates");
        final File apk = new File(dir, "StarIsle.apk");

        final int pendingCode = sp.getInt("pending_code", 0);
        if (pendingCode > 0 && apk.isFile() && pendingCode > myVersionCode()) {
            int tried = sp.getInt("install_tried", 0);
            if (onlyIfPending || tried != pendingCode) {
                if (onlyIfPending || canInstall()) {
                    installApk(apk, pendingCode);
                    return;
                }
            }
        }
        if (onlyIfPending) return;

        long last = sp.getLong("last_check", 0);
        if (System.currentTimeMillis() - last < CHECK_GAP_MS) return;
        checking = true;
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    int myCode = myVersionCode();
                    String body = httpGet(MANIFEST_URL);
                    if (body == null) return;
                    JSONObject j = new JSONObject(body);
                    int code = j.optInt("versionCode", 0);
                    String apkUrl = j.optString("apkUrl", "");
                    String notes = j.optString("notes", "");
                    sp.edit().putLong("last_check", System.currentTimeMillis()).apply();
                    Log.i(TAG, "update check: remote " + code + " local " + myCode);
                    if (code <= myCode || apkUrl.length() == 0) return;

                    if (!dir.isDirectory() && !dir.mkdirs()) return;
                    if (!download(apkUrl, apk)) return;
                    sp.edit().putInt("pending_code", code).putInt("install_tried", 0).apply();
                    Log.i(TAG, "update downloaded: v" + code + " " + notes);
                    final File f = apk;
                    runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            if (canInstall()) installApk(f, code);
                            else askInstallPermission();
                        }
                    });
                } catch (Throwable t) {
                    Log.w(TAG, "update check failed: " + t);
                } finally {
                    checking = false;
                }
            }
        }).start();
    }

    private int myVersionCode() {
        try {
            return getPackageManager().getPackageInfo(getPackageName(), 0).versionCode;
        } catch (Throwable t) {
            return 0;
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

    private void askInstallPermission() {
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
            getSharedPreferences(PREFS, 0).edit().putInt("install_tried", code).apply();
            Uri u = new Uri.Builder().scheme("content")
                    .authority(getPackageName() + ".apk")
                    .appendPath(apk.getName()).build();
            Intent i = new Intent(Intent.ACTION_VIEW);
            i.setDataAndType(u, "application/vnd.android.package-archive");
            i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        } catch (Throwable t) {
            Log.w(TAG, "install intent failed: " + t);
        }
    }

    private String httpGet(String url) {
        HttpURLConnection c = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(9000);
            c.setReadTimeout(9000);
            c.setInstanceFollowRedirects(true);
            if (c.getResponseCode() != 200) return null;
            InputStream in = c.getInputStream();
            ByteArrayOutputStream bo = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
            in.close();
            return new String(bo.toByteArray(), "UTF-8");
        } catch (Throwable t) {
            Log.w(TAG, "http get failed: " + t);
            return null;
        } finally {
            if (c != null) c.disconnect();
        }
    }

    private boolean download(String url, File out) {
        HttpURLConnection c = null;
        FileOutputStream fo = null;
        try {
            c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(12000);
            c.setReadTimeout(20000);
            c.setInstanceFollowRedirects(true);
            if (c.getResponseCode() != 200) return false;
            long total = c.getContentLength();
            if (total > 0 && total < 200 * 1024) return false;      // obviously not an apk
            InputStream in = c.getInputStream();
            File tmp = new File(out.getParentFile(), "StarIsle.tmp");
            fo = new FileOutputStream(tmp);
            byte[] buf = new byte[8192];
            long got = 0;
            int n;
            while ((n = in.read(buf)) > 0) { fo.write(buf, 0, n); got += n; }
            fo.flush();
            fo.close();
            fo = null;
            in.close();
            if (got < 200 * 1024) { tmp.delete(); return false; }
            if (out.exists()) out.delete();
            return tmp.renameTo(out);
        } catch (Throwable t) {
            Log.w(TAG, "download failed: " + t);
            return false;
        } finally {
            if (c != null) c.disconnect();
            if (fo != null) try { fo.close(); } catch (Throwable ignored) { }
        }
    }
}
