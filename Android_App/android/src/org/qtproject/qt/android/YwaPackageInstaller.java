package org.qtproject.qt.android;

import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.util.Log;

import androidx.core.content.FileProvider;

import java.io.File;

/**
 * WA+ 应用内更新安装辅助类（由 C++ Ywa_UpdateManager 通过 JNI 调用）。
 * 仅在用户点击「立即更新」并下载完成后调用，用于将私有 files/updates 下的 APK
 * 通过 FileProvider 授权给系统安装器安装，或引导用户开启「安装未知来源应用」权限。
 *
 * 注意：本方法直接在调用方线程同步执行，所有操作（查询安装权限、FileProvider 路径映射、
 * 携带 FLAG_ACTIVITY_NEW_TASK 的 startActivity）均不依赖主线程执行，严禁再用
 * runOnUiThread + FutureTask.get() 反向阻塞 Qt 界面线程，否则会造成跨线程死锁 ANR。
 */
public class YwaPackageInstaller {

    private static final String TAG = "YwaPackageInstaller";

    /**
     * @return 1 = 已调起系统安装界面；2 = 已打开「允许安装未知来源应用」设置页；0 = 失败
     */
    public static int installApk(final Context context, final String filePath) {
        if (context == null || filePath == null || filePath.isEmpty()) {
            return 0;
        }
        try {
            Log.i(TAG, "installApk start: " + filePath);
            File apkFile = new File(filePath);
            if (!apkFile.exists() || apkFile.length() <= 0) {
                Log.w(TAG, "apk file missing or empty");
                return 0;
            }

            PackageManager pm = context.getPackageManager();
            // Android 8.0（API 26）及以上需要先检查未知来源安装权限
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                boolean canInstall = pm.canRequestPackageInstalls();
                Log.i(TAG, "canRequestPackageInstalls=" + canInstall);
                if (!canInstall) {
                    Intent permissionIntent = new Intent(
                            Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + context.getPackageName()));
                    permissionIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    context.startActivity(permissionIntent);
                    Log.i(TAG, "opened unknown app sources settings");
                    return 2;
                }
            }

            String authority = context.getPackageName() + ".qtprovider";
            Uri apkUri = FileProvider.getUriForFile(context, authority, apkFile);
            Intent installIntent = new Intent(Intent.ACTION_VIEW);
            installIntent.setDataAndType(apkUri, "application/vnd.android.package-archive");
            installIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            context.startActivity(installIntent);
            Log.i(TAG, "system package installer started");
            return 1;
        } catch (ActivityNotFoundException | SecurityException e) {
            Log.e(TAG, "installApk failed", e);
            return 0;
        } catch (Exception e) {
            Log.e(TAG, "installApk unexpected error", e);
            return 0;
        }
    }
}
