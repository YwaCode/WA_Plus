package org.qtproject.qt.android;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;

import androidx.core.content.FileProvider;

import java.io.File;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * WA+ 应用内更新安装辅助类（由 C++ Ywa_UpdateManager 通过 JNI 调用）。
 * 仅在用户点击「立即更新」并下载完成后调用，用于将私有 files/updates 下的 APK
 * 通过 FileProvider 授权给系统安装器安装，或引导用户开启「安装未知来源应用」权限。
 */
public class YwaPackageInstaller {

    /**
     * @return 1 = 已调起系统安装界面；2 = 已打开「允许安装未知来源应用」设置页；0 = 失败
     */
    public static int installApk(final Activity activity, final String filePath) {
        if (activity == null || filePath == null || filePath.isEmpty()) {
            return 0;
        }
        try {
            FutureTask<Integer> task = new FutureTask<>(new Callable<Integer>() {
                @Override
                public Integer call() {
                    return doInstallOnUiThread(activity, filePath);
                }
            });
            activity.runOnUiThread(task);
            return task.get();
        } catch (Exception e) {
            e.printStackTrace();
            return 0;
        }
    }

    private static int doInstallOnUiThread(Activity activity, String filePath) {
        try {
            File apkFile = new File(filePath);
            if (!apkFile.exists() || apkFile.length() <= 0) {
                return 0;
            }

            // Android 8.0（API 26）及以上需要先检查未知来源安装权限
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
                PackageManager pm = activity.getPackageManager();
                if (!pm.canRequestPackageInstalls()) {
                    Intent permissionIntent = new Intent(
                            Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:" + activity.getPackageName()));
                    permissionIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    activity.startActivity(permissionIntent);
                    return 2;
                }
            }

            String authority = activity.getPackageName() + ".qtprovider";
            Uri apkUri = FileProvider.getUriForFile(activity, authority, apkFile);
            Intent installIntent = new Intent(Intent.ACTION_VIEW);
            installIntent.setDataAndType(apkUri, "application/vnd.android.package-archive");
            installIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
            activity.startActivity(installIntent);
            return 1;
        } catch (ActivityNotFoundException | SecurityException e) {
            e.printStackTrace();
            return 0;
        } catch (Exception e) {
            e.printStackTrace();
            return 0;
        }
    }
}
