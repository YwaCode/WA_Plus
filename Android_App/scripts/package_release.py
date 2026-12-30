#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""WA+ Mobile 一键发布打包脚本（自动生成/读取签名证书，输出已签名的 Release APK，专注国内平台上架）。

用法示例：
    python Android_App/scripts/package_release.py                     # 按 CMakeLists 工程版本（当前 1.0.0）打包
    python Android_App/scripts/package_release.py --version-code 5 --version-name 1.0.1

版本号约定（保持内容与版本一致）：
    - versionName 默认直接读取 Android_App/CMakeLists.txt 中 project(WA_Mobile VERSION x.y.z)，
      与 APK 文件名、安装包 manifest 及应用内「关于」显示同源；
    - versionCode 默认 4（1.0.0 首发版，延续此前测试版 0.1.1/versionCode 3 递增，可覆盖安装），
      之后每次对外发布必须手动 +1。

证书与密码保存在 Android_App/android/keystore/ 下（已加入 .gitignore，不会提交到 GitHub）。
务必自行备份 wa_plus_release.jks 与 signing.properties！丢失后无法以同一签名覆盖更新已发布应用。
正式成品统一输出到 Android_App/bin/，文件名为 WA_Plus_v<版本>_<ABI>_release.apk（已 gitignore），
并自动把 Windows 下 .apk 文件图标关联为软件图标 WA.ico。
"""

import argparse
import os
import pathlib
import secrets
import shutil
import string
import subprocess
import sys

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")

ANDROID_DIR = pathlib.Path(__file__).resolve().parents[1]
REPO_ROOT = ANDROID_DIR.parent
KEYSTORE_DIR = ANDROID_DIR / "android" / "keystore"
KEYSTORE_PATH = KEYSTORE_DIR / "wa_plus_release.jks"
SIGNING_PROPS = KEYSTORE_DIR / "signing.properties"
OUTPUT_DIR = ANDROID_DIR / "bin"
ICON_PATH = ANDROID_DIR / "resources" / "icons" / "WA.ico"
DEFAULT_VERSION_CODE = "4"


def read_project_version():
    """读取 CMakeLists.txt 中的 project(WA_Mobile VERSION x.y.z)，作为唯一版本来源。"""
    import re
    cmake_file = ANDROID_DIR / "CMakeLists.txt"
    match = re.search(r"project\s*\(\s*WA_Mobile\s+VERSION\s+([0-9]+(?:\.[0-9]+)*)",
                      cmake_file.read_text(encoding="utf-8"))
    if not match:
        raise RuntimeError(f"无法从 {cmake_file} 读取 project VERSION")
    return match.group(1)


def first_existing(paths):
    for p in paths:
        if p and pathlib.Path(p).exists():
            return str(p)
    return None


def detect_env():
    java_home = os.environ.get("JAVA_HOME")
    if not java_home or not (pathlib.Path(java_home) / "bin" / "java.exe").exists():
        java_home = first_existing([
            r"D:\FuckingApp\Java\jdk-19.0.2+7",
            r"C:\Program Files\Microsoft\jdk-17",
        ]) or java_home

    sdk_root = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT")
    sdk_root = first_existing([
        sdk_root,
        r"D:\FuckingApp\Android\Sdk",
        os.path.expandvars(r"%LOCALAPPDATA%\Android\Sdk"),
    ])

    ndk_root = os.environ.get("ANDROID_NDK_ROOT")
    if not ndk_root and sdk_root:
        ndk_dir = pathlib.Path(sdk_root) / "ndk"
        if ndk_dir.exists():
            candidates = sorted(ndk_dir.iterdir(), reverse=True)
            ndk_root = str(candidates[0]) if candidates else None

    qt_root = os.environ.get("QT_ROOT") or first_existing([
        r"D:\FuckingApp\Qt\6.8.3\android_arm64_v8a",
    ])
    qt_host = os.environ.get("QT_HOST_PATH") or first_existing([
        r"D:\FuckingApp\Qt\6.8.3\mingw_64",
        r"D:\FuckingApp\Qt\6.8.3\msvc2022_64",
    ])
    cmake_bin = first_existing([
        r"D:\FuckingApp\Qt\Tools\CMake_64\bin\cmake.exe",
        shutil.which("cmake"),
    ])

    missing = [name for name, val in [
        ("JAVA_HOME", java_home), ("ANDROID_HOME", sdk_root), ("ANDROID_NDK_ROOT", ndk_root),
        ("QT_ROOT", qt_root), ("QT_HOST_PATH", qt_host), ("CMAKE", cmake_bin),
    ] if not val]
    if missing:
        raise RuntimeError(f"未找到以下构建环境，请设置对应环境变量后重试: {', '.join(missing)}")

    env = dict(os.environ)
    env["JAVA_HOME"] = java_home
    env["ANDROID_HOME"] = sdk_root
    env["ANDROID_SDK_ROOT"] = sdk_root
    env["ANDROID_NDK_ROOT"] = ndk_root
    env["PATH"] = os.pathsep.join([
        str(pathlib.Path(java_home) / "bin"),
        str(pathlib.Path(cmake_bin).parent),
        env.get("PATH", ""),
    ])
    return env, {
        "java_home": java_home, "sdk_root": sdk_root, "ndk_root": ndk_root,
        "qt_root": qt_root, "qt_host": qt_host, "cmake_bin": cmake_bin,
    }


def read_props(path):
    props = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        props[k.strip()] = v.strip()
    return props


def ensure_keystore(env, paths):
    KEYSTORE_DIR.mkdir(parents=True, exist_ok=True)
    if KEYSTORE_PATH.exists() and SIGNING_PROPS.exists():
        return read_props(SIGNING_PROPS)

    password = "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(20))
    keytool = pathlib.Path(env["JAVA_HOME"]) / "bin" / "keytool.exe"
    if not KEYSTORE_PATH.exists():
        print(f"[签名] 生成新证书: {KEYSTORE_PATH}")
        subprocess.run([
            str(keytool), "-genkeypair", "-v",
            "-keystore", str(KEYSTORE_PATH),
            "-storetype", "JKS",
            "-alias", "wa_plus",
            "-keyalg", "RSA", "-keysize", "4096",
            "-validity", "36500",
            "-storepass", password, "-keypass", password,
            "-dname", "CN=WAPlus, OU=YWACode, O=YWACode, L=Shanghai, ST=Shanghai, C=CN",
        ], check=True, env=env)
    SIGNING_PROPS.write_text(
        f"storeFile={KEYSTORE_PATH.as_posix()}\n"
        f"storePassword={password}\n"
        f"keyAlias=wa_plus\n"
        f"keyPassword={password}\n",
        encoding="utf-8",
    )
    print(f"[签名] 已生成 {SIGNING_PROPS}，请务必备份整个 {KEYSTORE_DIR} 目录！")
    return read_props(SIGNING_PROPS)


def apply_apk_file_icon(ico_path):
    """在当前用户的 Windows 资源管理器中，把 .apk 文件图标设为软件图标 WA.ico。"""
    if sys.platform != "win32" or not ico_path.exists():
        return
    import ctypes
    import winreg

    prog_id = "WAPlusAPK"
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, r"Software\Classes\.apk", 0, winreg.KEY_SET_VALUE) as key:
        winreg.SetValueEx(key, "", 0, winreg.REG_SZ, prog_id)
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, rf"Software\Classes\{prog_id}", 0, winreg.KEY_SET_VALUE) as key:
        winreg.SetValueEx(key, "", 0, winreg.REG_SZ, "WA+ Android Application")
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, rf"Software\Classes\{prog_id}\DefaultIcon", 0, winreg.KEY_SET_VALUE) as key:
        winreg.SetValueEx(key, "", 0, winreg.REG_SZ, f'"{ico_path.resolve()}"')
    # SHCNE_ASSOCCHANGED：通知资源管理器立即刷新文件类型图标缓存
    ctypes.windll.shell32.SHChangeNotify(0x08000000, 0x0000, None, None)
    print(f"[图标] .apk 文件图标已关联为: {ico_path}")


def main():
    parser = argparse.ArgumentParser(description="WA+ Mobile Release 签名打包")
    parser.add_argument("--abi", default="arm64-v8a", help="目标 ABI（默认 arm64-v8a）")
    parser.add_argument("--version-code", default=DEFAULT_VERSION_CODE,
                        help=f"整数版本号，每次对外发布递增（默认 {DEFAULT_VERSION_CODE}，对应 1.0.0）")
    parser.add_argument("--version-name", default=None,
                        help="展示版本名（默认读取 CMakeLists 的 PROJECT_VERSION）")
    parser.add_argument("-j", "--jobs", default="8", help="编译并行数（默认 8）")
    parser.add_argument("--no-file-icon", action="store_true", help="不修改 Windows 的 .apk 文件图标关联")
    args = parser.parse_args()
    if not args.version_name:
        args.version_name = read_project_version()
    print(f"[版本] versionName={args.version_name}  versionCode={args.version_code}")

    env, paths = detect_env()
    props = ensure_keystore(env, paths)

    env["QT_ANDROID_KEYSTORE_PATH"] = str(pathlib.Path(props["storeFile"]).resolve())
    env["QT_ANDROID_KEYSTORE_ALIAS"] = props["keyAlias"]
    env["QT_ANDROID_KEYSTORE_STORE_PASS"] = props["storePassword"]
    env["QT_ANDROID_KEYSTORE_KEY_PASS"] = props["keyPassword"]

    build_dir = ANDROID_DIR / "build" / f"package-{args.abi}-Release"
    build_dir.mkdir(parents=True, exist_ok=True)

    configure_cmd = [
        paths["cmake_bin"], "-S", str(ANDROID_DIR), "-B", str(build_dir),
        "-G", "Ninja",
        "-DCMAKE_TOOLCHAIN_FILE=" + str(pathlib.Path(paths["ndk_root"]) / "build/cmake/android.toolchain.cmake"),
        "-DANDROID_ABI=" + args.abi,
        "-DANDROID_SDK_ROOT=" + paths["sdk_root"].replace("\\", "/"),
        "-DANDROID_PLATFORM=android-26",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DQT_ROOT=" + paths["qt_root"],
        "-DCMAKE_PREFIX_PATH=" + paths["qt_root"],
        "-DCMAKE_FIND_ROOT_PATH=" + paths["qt_root"],
        "-DQt6_DIR=" + str(pathlib.Path(paths["qt_root"]) / "lib" / "cmake" / "Qt6").replace("\\", "/"),
        "-DQT_HOST_PATH=" + paths["qt_host"],
        "-DQT_ANDROID_SIGN_APK=ON",
        "-DQT_ANDROID_VERSION_CODE=" + str(args.version_code),
        "-DQT_ANDROID_VERSION_NAME=" + args.version_name,
    ]

    print("[1/3] 配置 CMake Release ...")
    subprocess.run(configure_cmd, check=True, env=env)

    print("[2/3] 编译并签名 APK ...")
    subprocess.run([
        paths["cmake_bin"], "--build", str(build_dir),
        "--target", "WA_Mobile_make_apk", "-j", str(args.jobs),
    ], check=True, env=env)

    out_dir = OUTPUT_DIR
    out_dir.mkdir(parents=True, exist_ok=True)

    # Qt 6.8 最终 APK 落在 android-build/WA_Mobile.apk（已签名），部分版本在 android-build-WA_Mobile/
    final_apks = list(build_dir.glob("android-build*/WA_Mobile.apk"))
    if not final_apks:
        final_apks = list(build_dir.glob("android-build*/build/outputs/apk/release/*-signed.apk"))
    built_apks = sorted(final_apks, key=lambda p: p.stat().st_mtime, reverse=True)
    signed_apk = None
    if built_apks:
        src = built_apks[0]
        dst = out_dir / f"WA_Plus_v{args.version_name}_{args.abi}_release.apk"
        shutil.copy2(src, dst)
        signed_apk = dst

    print("\n[3/3] 校验签名 ...")
    apksigner = pathlib.Path(paths["sdk_root"]) / "build-tools" / "35.0.0" / "apksigner.bat"
    if signed_apk:
        if apksigner.exists():
            subprocess.run(
                [str(apksigner), "verify", "--verbose", "--print-certs", str(signed_apk)],
                check=True, env=env,
            )
        else:
            print("警告：未找到 apksigner，跳过 APK 签名校验")
    else:
        raise RuntimeError("未找到打包生成的 APK 产物，请检查上方 androiddeployqt 日志")

    if not args.no_file_icon:
        apply_apk_file_icon(ICON_PATH)

    print("\n打包完成！产物目录：" + str(out_dir))
    if signed_apk:
        print("  APK (国内应用市场 / 直接安装): " + str(signed_apk))


if __name__ == "__main__":
    main()
