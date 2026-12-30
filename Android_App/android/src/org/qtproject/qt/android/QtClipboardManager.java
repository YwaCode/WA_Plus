package org.qtproject.qt.android;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;

/**
 * 隐私合规替代实现：覆盖 Qt6Android.jar 中的同名类（打包时从 jar 剔除原类）。
 *
 * 原版 QtClipboardManager 在构造时即向系统注册 OnPrimaryClipChangedListener，且 Qt Quick 的
 * TextInput / TextEdit 在剪贴板变化或查询 canPaste 时会调用 hasClipboardText / getClipboardText，
 * 进而触发 ClipboardManager.getPrimaryClipDescription / getPrimaryClip 读取系统剪贴板，
 * 造成「频繁读取剪贴板」的合规风险。
 *
 * 本实现保持与 Qt 平台剪贴板插件完全相同的方法签名，但：
 *   1) 不注册任何剪贴板变化监听；
 *   2) 所有读取类方法直接返回空结果，绝不调用 getPrimaryClip / getPrimaryClipDescription /
 *      hasPrimaryClip 等系统读取接口；
 *   3) 仅保留写入能力（供 Qt 内部极少数场景兜底）；应用自身「一键复制」由 C++ 直接写入系统剪贴板。
 */
class QtClipboardManager
{
    static native void onClipboardDataChanged(long nativePointer);

    private final Context m_context;
    private ClipboardManager m_clipboardManager = null;

    QtClipboardManager(Context context, long nativePointer)
    {
        m_context = context;
        // 不调用 getSystemService(CLIPBOARD_SERVICE)，也不注册 OnPrimaryClipChangedListener
    }

    private ClipboardManager clipboardManager()
    {
        if (m_clipboardManager == null && m_context != null)
        {
            m_clipboardManager = (ClipboardManager) m_context.getSystemService(Context.CLIPBOARD_SERVICE);
        }
        return m_clipboardManager;
    }

    @UsedFromNativeCode
    void clearClipData()
    {
        // 不主动清空或读取系统剪贴板
    }

    @UsedFromNativeCode
    void setClipboardText(Context context, String text)
    {
        try
        {
            ClipboardManager manager = clipboardManager();
            if (manager != null)
            {
                manager.setPrimaryClip(ClipData.newPlainText("text/plain", text));
            }
        }
        catch (Exception ignored)
        {
        }
    }

    static boolean hasClipboardText(Context context)
    {
        return false;
    }

    @UsedFromNativeCode
    boolean hasClipboardText()
    {
        return false;
    }

    @UsedFromNativeCode
    String getClipboardText()
    {
        return "";
    }

    @UsedFromNativeCode
    void setClipboardHtml(Context context, String text, String html)
    {
        try
        {
            ClipboardManager manager = clipboardManager();
            if (manager != null)
            {
                manager.setPrimaryClip(ClipData.newHtmlText("text/html", text, html));
            }
        }
        catch (Exception ignored)
        {
        }
    }

    @UsedFromNativeCode
    boolean hasClipboardHtml()
    {
        return false;
    }

    @UsedFromNativeCode
    String getClipboardHtml()
    {
        return "";
    }

    @UsedFromNativeCode
    void setClipboardUri(Context context, String uriString)
    {
        // 不支持 URI 剪贴板写入，保持空实现避免访问系统剪贴板读取接口
    }

    @UsedFromNativeCode
    boolean hasClipboardUri()
    {
        return false;
    }

    @UsedFromNativeCode
    String[] getClipboardUris()
    {
        return new String[0];
    }
}
