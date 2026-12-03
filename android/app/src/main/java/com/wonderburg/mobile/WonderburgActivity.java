package com.wonderburg.mobile;

import android.app.AlertDialog;
import android.app.ProgressDialog;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.Settings;
import android.view.View;
import org.json.JSONArray;
import org.json.JSONObject;
import org.libsdl.app.SDLActivity;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;

public class WonderburgActivity extends SDLActivity {
    private static final String RELEASE_API =
        "https://api.github.com/repos/jackeyloveseven/wonderburg-mobile/releases/latest";
    private static final String RELEASE_PAGE =
        "https://github.com/jackeyloveseven/wonderburg-mobile/releases/latest";

    private static volatile WonderburgActivity sInstance = null;
    private volatile File pendingInstallFile = null;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        sInstance = this;
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        super.onCreate(savedInstanceState);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        hideSystemUI();
        new Handler(Looper.getMainLooper()).postDelayed(() -> checkForOtaUpdate(false), 1800);
    }

    @Override
    protected void onResume() {
        super.onResume();
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        hideSystemUI();
        File pending = pendingInstallFile;
        if (pending != null && pending.exists()) {
            if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O || getPackageManager().canRequestPackageInstalls()) {
                pendingInstallFile = null;
                launchApkInstaller(pending);
            }
        }
    }

    @Override
    protected void onDestroy() {
        if (sInstance == this) sInstance = null;
        super.onDestroy();
    }

    public static void requestManualOtaCheck() {
        WonderburgActivity act = sInstance;
        if (act != null && !act.isFinishing()) {
            act.runOnUiThread(() -> act.checkForOtaUpdate(true));
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            hideSystemUI();
        }
    }

    private void hideSystemUI() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.KITKAT) {
            getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_FULLSCREEN
            );
        }
    }

    private static int[] parseSemver(String tag) {
        if (tag == null) return new int[] {0, 0, 0};
        String s = tag.trim();
        if (s.startsWith("v") || s.startsWith("V")) s = s.substring(1);
        int dash = s.indexOf('-');
        if (dash >= 0) s = s.substring(0, dash);
        String[] parts = s.split("\\.");
        int[] out = new int[] {0, 0, 0};
        for (int i = 0; i < Math.min(3, parts.length); i++) {
            try { out[i] = Integer.parseInt(parts[i].replaceAll("[^0-9]", "")); } catch (Exception ignored) {}
        }
        return out;
    }

    private static boolean isRemoteNewer(String remoteTag, String localVer) {
        int[] r = parseSemver(remoteTag);
        int[] l = parseSemver(localVer);
        for (int i = 0; i < 3; i++) {
            if (r[i] != l[i]) return r[i] > l[i];
        }
        return false;
    }

    private void openUrlInBrowser(String url) {
        try {
            Intent i = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
        } catch (Exception ignored) {}
    }

    private void checkForOtaUpdate(boolean manual) {
        final ProgressDialog checkingDlg;
        if (manual && !isFinishing()) {
            checkingDlg = new ProgressDialog(this);
            checkingDlg.setMessage("正在检查更新...");
            checkingDlg.setIndeterminate(true);
            checkingDlg.setCancelable(true);
            checkingDlg.show();
        } else {
            checkingDlg = null;
        }

        new Thread(() -> {
            String errMsg = null;
            String tag = "";
            String body = "发现新版本，建议立即更新。";
            String apkUrl = null;
            String localVer = "1.0.0";
            try {
                localVer = getPackageManager().getPackageInfo(getPackageName(), 0).versionName;
                boolean apiOk = false;
                try {
                    HttpURLConnection conn = (HttpURLConnection) new URL(RELEASE_API).openConnection();
                    conn.setRequestMethod("GET");
                    conn.setRequestProperty("Accept", "application/vnd.github+json");
                    conn.setRequestProperty("User-Agent", "WonderburgMobile/" + localVer);
                    conn.setConnectTimeout(12000);
                    conn.setReadTimeout(12000);
                    int code = conn.getResponseCode();
                    if (code == 200) {
                        BufferedReader br = new BufferedReader(new InputStreamReader(conn.getInputStream(), "UTF-8"));
                        StringBuilder sb = new StringBuilder();
                        String line;
                        while ((line = br.readLine()) != null) sb.append(line).append('\n');
                        br.close();

                        JSONObject json = new JSONObject(sb.toString());
                        tag = json.optString("tag_name", "");
                        body = json.optString("body", body);
                        JSONArray assets = json.optJSONArray("assets");
                        if (assets != null) {
                            for (int i = 0; i < assets.length(); i++) {
                                JSONObject a = assets.getJSONObject(i);
                                String u = a.optString("browser_download_url", "");
                                if (u.endsWith(".apk")) {
                                    apkUrl = u;
                                    break;
                                }
                            }
                        }
                        apiOk = !tag.isEmpty();
                    } else {
                        errMsg = "GitHub API HTTP " + code;
                    }
                    conn.disconnect();
                } catch (Exception e) {
                    errMsg = e.getClass().getSimpleName() + ": " + e.getMessage();
                }

                // Fallback: read Location redirect header from /releases/latest (bypasses API rate limit)
                if (!apiOk) {
                    try {
                        HttpURLConnection rconn = (HttpURLConnection) new URL(RELEASE_PAGE).openConnection();
                        rconn.setInstanceFollowRedirects(false);
                        rconn.setRequestMethod("HEAD");
                        rconn.setRequestProperty("User-Agent", "WonderburgMobile/" + localVer);
                        rconn.setConnectTimeout(12000);
                        rconn.setReadTimeout(12000);
                        int rcode = rconn.getResponseCode();
                        String loc = rconn.getHeaderField("Location");
                        rconn.disconnect();
                        if ((rcode == 301 || rcode == 302) && loc != null && loc.contains("/tag/")) {
                            tag = loc.substring(loc.lastIndexOf("/tag/") + 5).trim();
                            if (!tag.isEmpty()) {
                                apkUrl = "https://github.com/jackeyloveseven/wonderburg-mobile/releases/download/"
                                    + tag + "/wonderburg-" + tag + "-slim.apk";
                                errMsg = null;
                            }
                        }
                    } catch (Exception e2) {
                        if (errMsg == null) errMsg = e2.getClass().getSimpleName() + ": " + e2.getMessage();
                    }
                }
            } catch (Exception e) {
                errMsg = e.getClass().getSimpleName() + ": " + e.getMessage();
            }

            final String fTag = tag;
            final String fBody = body;
            final String fApkUrl = apkUrl;
            final String fLocal = localVer;
            final String fErr = errMsg;

            runOnUiThread(() -> {
                if (checkingDlg != null && checkingDlg.isShowing()) {
                    try { checkingDlg.dismiss(); } catch (Exception ignored) {}
                }
                if (isFinishing()) return;
                if (!fTag.isEmpty() && isRemoteNewer(fTag, fLocal) && fApkUrl != null) {
                    showUpdateDialog(fTag, fBody, fApkUrl);
                } else if (manual) {
                    if (!fTag.isEmpty() && !isRemoteNewer(fTag, fLocal)) {
                        new AlertDialog.Builder(this)
                            .setTitle("已是最新版本")
                            .setMessage("当前版本 v" + fLocal + " 已是最新。")
                            .setPositiveButton("确定", null)
                            .show();
                    } else {
                        new AlertDialog.Builder(this)
                            .setTitle("检查更新失败")
                            .setMessage("无法连接到 GitHub Release。\n" + (fErr != null ? fErr : "请检查网络或代理设置。"))
                            .setPositiveButton("浏览器查看", (d, w) -> openUrlInBrowser(RELEASE_PAGE))
                            .setNegativeButton("确定", null)
                            .show();
                    }
                }
            });
        }).start();
    }

    private void showUpdateDialog(String tag, String notes, String apkUrl) {
        if (isFinishing()) return;
        String msg = (notes == null || notes.trim().isEmpty()) ? "发现新版本，建议立即更新。" : notes.trim();
        if (msg.length() > 360) msg = msg.substring(0, 360) + "...";
        new AlertDialog.Builder(this)
            .setTitle("发现新版本 " + tag)
            .setMessage(msg)
            .setPositiveButton("立即更新", (d, w) -> downloadAndInstall(apkUrl))
            .setNeutralButton("浏览器下载", (d, w) -> openUrlInBrowser(apkUrl))
            .setNegativeButton("稍后再说", null)
            .show();
    }

    private void launchApkInstaller(File apkFile) {
        if (isFinishing() || apkFile == null || !apkFile.exists()) return;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && !getPackageManager().canRequestPackageInstalls()) {
            pendingInstallFile = apkFile;
            new AlertDialog.Builder(this)
                .setTitle("需要安装权限")
                .setMessage("更新包已下载完成，请先开启「允许来自此来源的应用」安装权限，返回后将自动继续安装。")
                .setPositiveButton("去开启", (d, w) -> {
                    try {
                        Intent perm = new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + getPackageName()));
                        startActivity(perm);
                    } catch (Exception e) {
                        openUrlInBrowser(RELEASE_PAGE);
                    }
                })
                .setNegativeButton("取消", null)
                .show();
            return;
        }
        Uri uri = Uri.parse("content://" + getPackageName() + ".ota/" + apkFile.getName());
        Intent intent = new Intent(Intent.ACTION_VIEW);
        intent.setDataAndType(uri, "application/vnd.android.package-archive");
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(intent);
    }

    private void downloadAndInstall(String apkUrl) {
        ProgressDialog pd = new ProgressDialog(this);
        pd.setTitle("正在下载更新...");
        pd.setProgressStyle(ProgressDialog.STYLE_HORIZONTAL);
        pd.setMax(100);
        pd.setCancelable(false);
        pd.show();

        new Thread(() -> {
            try {
                File dir = getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS);
                if (dir != null && !dir.exists()) dir.mkdirs();
                File tmpFile = new File(dir, "wonderburg-update.apk.tmp");
                File outFile = new File(dir, "wonderburg-update.apk");

                String curUrl = apkUrl;
                HttpURLConnection conn = null;
                for (int hop = 0; hop < 6; hop++) {
                    conn = (HttpURLConnection) new URL(curUrl).openConnection();
                    conn.setInstanceFollowRedirects(false);
                    conn.setRequestProperty("User-Agent", "WonderburgMobile/OTA");
                    conn.setConnectTimeout(15000);
                    conn.setReadTimeout(30000);
                    int code = conn.getResponseCode();
                    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
                        String next = conn.getHeaderField("Location");
                        conn.disconnect();
                        if (next == null || next.isEmpty()) throw new IllegalStateException("Empty redirect");
                        curUrl = new URL(new URL(curUrl), next).toString();
                        continue;
                    }
                    if (code != 200) {
                        conn.disconnect();
                        throw new IllegalStateException("HTTP " + code);
                    }
                    break;
                }
                if (conn == null) throw new IllegalStateException("No connection");

                int total = conn.getContentLength();
                InputStream in = conn.getInputStream();
                FileOutputStream out = new FileOutputStream(tmpFile);
                byte[] buf = new byte[16384];
                long got = 0;
                int n;
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                    got += n;
                    if (total > 0) {
                        int pct = (int) ((got * 100L) / total);
                        runOnUiThread(() -> pd.setProgress(pct));
                    }
                }
                out.flush();
                out.close();
                in.close();
                conn.disconnect();

                if (got < 1_000_000L) {
                    tmpFile.delete();
                    throw new IllegalStateException("APK size invalid (" + got + " bytes)");
                }
                if (outFile.exists()) outFile.delete();
                if (!tmpFile.renameTo(outFile)) {
                    throw new IllegalStateException("Failed to finalize APK file");
                }

                runOnUiThread(() -> {
                    pd.dismiss();
                    launchApkInstaller(outFile);
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    pd.dismiss();
                    new AlertDialog.Builder(this)
                        .setTitle("更新下载失败")
                        .setMessage("下载未完成：" + e.getMessage() + "\n可使用浏览器直接下载安装包。")
                        .setPositiveButton("浏览器下载", (d, w) -> openUrlInBrowser(apkUrl))
                        .setNegativeButton("确定", null)
                        .show();
                });
            }
        }).start();
    }
}
