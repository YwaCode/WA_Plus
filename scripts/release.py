#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""WA+ 一键发布脚本（Windows Inno 安装包 + Android 签名 APK + GitHub Release 上传）。

常用用法（在仓库根目录执行）：
    # 打包双端安装包到「发布安装包文件/」（版本号默认取根 CMakeLists 的 project VERSION）
    python scripts/release.py

    # 打包双端并创建/更新 GitHub Release、上传安装包（需 git credential 已登录 GitHub）
    python scripts/release.py --publish --notes-file release_notes.md

    # 指定安卓 versionCode（每次对外发布安卓版需递增）
    python scripts/release.py --version-code 5

约定：
    - Windows 资产名：WA_Plus_v<版本>_Windows_x64_Setup.exe
    - Android 资产名：WA_Plus_v<版本>_Android_arm64-v8a.apk
    - 双端应用内更新检测均匹配 GitHub 最新 Release 中的 .exe（Windows）或 .apk（Android）资产。
"""

import argparse
import hashlib
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import urllib.parse

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT_DIR = ROOT / "发布安装包文件"
WIN_BUILD_DIR = ROOT / "out" / "build" / "x64-release"
WIN_STAGE_DIR = ROOT / "out" / "package" / "win_stage"
ISS_FILE = ROOT / "installer" / "WAPlus.iss"

QT_MSVCRT = pathlib.Path(r"D:\FuckingApp\Qt\6.8.3\msvc2022_64")
CMAKE_EXE = pathlib.Path(r"D:\FuckingApp\Qt\Tools\CMake_64\bin\cmake.exe")
ISCC_EXE = pathlib.Path(r"D:\FuckingApp\Inno Setup 7\ISCC.exe")
VCVARS_BAT = pathlib.Path(r"D:\FuckingApp\VS2026\Community\VC\Auxiliary\Build\vcvars64.bat")

REPO_OWNER = "YwaCode"
REPO_NAME = "WA_Plus"
REPO_API = f"https://api.github.com/repos/{REPO_OWNER}/{REPO_NAME}"


def clean_env():
    """剔除超大环境变量（如 WorkBuddy MCP 配置），避免 Windows 子进程环境块超限。"""
    env = {}
    for k, v in os.environ.items():
        if len(v) > 8192:
            continue
        env[k] = v
    return env


def run(cmd, env=None, check=True, cwd=None):
    print("[执行]", " ".join(str(c) for c in cmd))
    return subprocess.run([str(c) for c in cmd], env=env or clean_env(), cwd=cwd, check=check)


MSVC_TOOLSET = pathlib.Path(r"D:\FuckingApp\VS2026\Community\VC\Tools\MSVC\14.52.37025")
WIN_SDK_VER = "10.0.26100.0"
WIN_SDK_ROOT = pathlib.Path(r"C:\Program Files (x86)\Windows Kits\10")


def run_vc(cmd_str):
    """配置 MSVC 编译环境并执行命令。

    显式设置 PATH / INCLUDE / LIB（不调用 vcvars64.bat 中的 reg.exe 注册表查询，兼容沙箱限制），
    写入纯 ASCII 临时 bat 执行，避免多层引号转义问题。
    """
    work_dir = ROOT / "out" / "package"
    work_dir.mkdir(parents=True, exist_ok=True)
    bat_path = work_dir / "_vc_run.bat"
    msvc_bin = MSVC_TOOLSET / "bin" / "Hostx64" / "x64"
    sdk_bin = WIN_SDK_ROOT / "bin" / WIN_SDK_VER / "x64"
    sdk_inc = WIN_SDK_ROOT / "Include" / WIN_SDK_VER
    sdk_lib = WIN_SDK_ROOT / "Lib" / WIN_SDK_VER
    include_dirs = [
        MSVC_TOOLSET / "include",
        sdk_inc / "ucrt",
        sdk_inc / "shared",
        sdk_inc / "um",
        sdk_inc / "winrt",
        sdk_inc / "cppwinrt",
    ]
    lib_dirs = [MSVC_TOOLSET / "lib" / "x64", sdk_lib / "ucrt" / "x64", sdk_lib / "um" / "x64"]
    path_prefix = f"{msvc_bin};{sdk_bin};{CMAKE_EXE.parent};{qt_paths_dir()}"
    bat_path.write_text(
        "@echo off\r\n"
        f'set "PATH={path_prefix};%PATH%"\r\n'
        f'set "INCLUDE={";".join(str(p) for p in include_dirs)}"\r\n'
        f'set "LIB={";".join(str(p) for p in lib_dirs)}"\r\n'
        f"{cmd_str}\r\n"
        "if errorlevel 1 exit /b 1\r\n",
        encoding="ascii",
    )
    print("[MSVC]", cmd_str)
    subprocess.run(["cmd.exe", "/d", "/c", str(bat_path)], env=clean_env(), check=True)


def qt_paths_dir():
    return str(QT_MSVCRT / "bin")


def read_version():
    cmake_text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"project\s*\(\s*WA\+\s+VERSION\s+([0-9]+(?:\.[0-9]+)*)", cmake_text)
    if not m:
        raise RuntimeError("无法从根 CMakeLists.txt 读取 project(WA+ VERSION ...)")
    return m.group(1)


def sha256_of(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def deploy_msvc_crt(stage_dir):
    redist_root = pathlib.Path(r"D:\FuckingApp\VS2026\Community\VC\Redist\MSVC")
    candidates = sorted(redist_root.glob("14.*/x64/Microsoft.VC1*.CRT"), reverse=True)
    for crt_dir in candidates:
        dlls = [p for p in crt_dir.glob("*.dll") if p.name.lower() in (
            "concrt140.dll", "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll",
            "msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll", "vccorlib140.dll",
            "vcruntime140.dll", "vcruntime140_1.dll", "vcruntime140_threads.dll",
        )]
        if dlls:
            for dll in dlls:
                dst = stage_dir / dll.name
                if not dst.exists():
                    shutil.copy2(dll, dst)
            print(f"[CRT] 已从 {crt_dir} 补充 MSVC 运行时库 ({len(dlls)} 个)")
            return
    print("[警告] 未找到 MSVC CRT 可再发行目录，若目标机器缺运行库可能无法启动")


def package_windows(version):
    print("\n========== 打包 Windows 安装包 ==========")
    qt_bin = str(QT_MSVCRT / "bin")
    # 1. 重新配置 + Release 编译（CMake 变更后先 configure 再 build）
    configure_cmd = (
        f'"{CMAKE_EXE}" -S "{ROOT}" -B "{WIN_BUILD_DIR}" -G Ninja '
        f'-DCMAKE_BUILD_TYPE=Release -DQT_ROOT="{QT_MSVCRT.as_posix()}"'
    )
    build_cmd = f'"{CMAKE_EXE}" --build "{WIN_BUILD_DIR}" --target "WA+" -j 8'
    run_vc(f"{configure_cmd} && {build_cmd}")

    # 2. 准备独立分发暂存目录（不带入本机 config 等私有运行数据）
    if WIN_STAGE_DIR.exists():
        shutil.rmtree(WIN_STAGE_DIR)
    WIN_STAGE_DIR.mkdir(parents=True, exist_ok=True)

    bin_dir = ROOT / "bin"
    for name in ("WA+.exe", "ElaWidgetTools.dll"):
        src = bin_dir / name
        if not src.exists():
            raise RuntimeError(f"未找到编译产物 {src}")
        shutil.copy2(src, WIN_STAGE_DIR / name)
    for sub in ("3d", "yolo"):
        src_dir = bin_dir / sub
        if src_dir.exists():
            shutil.copytree(src_dir, WIN_STAGE_DIR / sub, dirs_exist_ok=True)

    # 3. windeployqt 部署 Qt 运行库、插件、WebEngine 资源与 MSVC 运行时
    windeployqt = QT_MSVCRT / "bin" / "windeployqt.exe"
    run_vc(
        f'set "PATH={qt_bin};%PATH%" && '
        f'"{windeployqt}" --release --compiler-runtime --include-soft-plugins '
        f'--dir "{WIN_STAGE_DIR}" "{WIN_STAGE_DIR / "WA+.exe"}" "{WIN_STAGE_DIR / "ElaWidgetTools.dll"}"'
    )

    # 检查 WebEngine 关键文件是否就位（未自动部署时显式补拷）
    if (WIN_STAGE_DIR / "Qt6WebEngineCore.dll").exists():
        qt_res = QT_MSVCRT / "resources"
        for pak in ("qtwebengine_resources.pak", "qtwebengine_resources_100p.pak", "qtwebengine_resources_200p.pak"):
            src_pak = qt_res / pak
            dst_pak = WIN_STAGE_DIR / "resources" / pak
            if src_pak.exists() and not dst_pak.exists():
                dst_pak.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src_pak, dst_pak)
        locale_src = QT_MSVCRT / "translations" / "qtwebengine_locales"
        locale_dst = WIN_STAGE_DIR / "translations" / "qtwebengine_locales"
        if locale_src.exists() and not locale_dst.exists():
            shutil.copytree(locale_src, locale_dst)
        proc = QT_MSVCRT / "lib" / "QtWebEngineProcessd.exe"
        proc_rel = QT_MSVCRT / "bin" / "QtWebEngineProcess.exe"
        for cand in (proc_rel, QT_MSVCRT / "libexec" / "QtWebEngineProcess.exe"):
            if cand.exists() and not (WIN_STAGE_DIR / cand.name).exists():
                shutil.copy2(cand, WIN_STAGE_DIR / cand.name)

    # 3.5 补充 MSVC 可再发行运行时 DLL（VS2026 目录为 Microsoft.VC145.CRT，windeployqt 旧规则可能漏拷）
    deploy_msvc_crt(WIN_STAGE_DIR)

    # 4. Inno Setup 7 编译安装包
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    icon = ROOT / "Windows_App" / "Resource" / "MyLogo" / "WA.ico"
    run([
        ISCC_EXE,
        f"/DAppVersion={version}",
        f"/DSourceDir={str(WIN_STAGE_DIR)}",
        f"/DOutputDir={str(OUT_DIR)}",
        f"/DSetupIcon={icon}",
        ISS_FILE,
    ])
    setup_exe = OUT_DIR / f"WA_Plus_v{version}_Windows_x64_Setup.exe"
    if not setup_exe.exists():
        raise RuntimeError(f"Inno Setup 未生成预期文件: {setup_exe}")
    print("[完成] Windows 安装包：", setup_exe)
    return setup_exe


def package_android(version, version_code):
    print("\n========== 打包 Android 签名 APK ==========")
    run([
        sys.executable,
        ROOT / "Android_App" / "scripts" / "package_release.py",
        "--version-code", str(version_code),
        "--version-name", version,
        "--no-file-icon",
    ])
    src_apk = ROOT / "Android_App" / "bin" / f"WA_Plus_v{version}_arm64-v8a_release.apk"
    if not src_apk.exists():
        raise RuntimeError(f"未找到安卓打包产物: {src_apk}")
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    dst_apk = OUT_DIR / f"WA_Plus_v{version}_Android_arm64-v8a.apk"
    shutil.copy2(src_apk, dst_apk)
    print("[完成] Android APK：", dst_apk)
    return dst_apk


def get_github_token():
    # 显式指定 username，避免凭据管理器存有多个 GitHub 账号时弹出交互选择窗口而阻塞脚本
    gh_user = os.environ.get("GITHUB_USER", "YwaCode")
    proc = subprocess.run(
        ["git", "credential", "fill"],
        input=f"protocol=https\nhost=github.com\nusername={gh_user}\n\n",
        text=True, capture_output=True, check=True, timeout=30,
    )
    for line in proc.stdout.splitlines():
        if line.startswith("password="):
            return line.split("=", 1)[1].strip()
    raise RuntimeError("git credential 中未找到 github.com 凭据，请先执行 git push 登录一次 GitHub")


def curl_api(args, token, extra=()):
    # --ssl-no-revoke：Windows schannel 走代理时不做证书吊销检查，仍完整校验证书链
    cmd = [
        "curl.exe", "--ssl-no-revoke", "-sS", "--fail-with-body",
        "-H", f"Authorization: Bearer {token}",
        "-H", "Accept: application/vnd.github+json",
        *args,
    ]
    proc = subprocess.run(cmd, env=clean_env(), capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(f"GitHub API 调用失败：{proc.stderr or proc.stdout}")
    return json.loads(proc.stdout) if proc.stdout.strip() else {}


def publish_release(version, win_exe, apk_file, notes, title=None):
    print("\n========== 发布到 GitHub Release ==========")
    token = get_github_token()
    tag = f"v{version}"
    release_title = title or f"WA+ {tag}"

    existing = subprocess.run(
        ["curl.exe", "--ssl-no-revoke", "-sS", "-H", f"Authorization: Bearer {token}", f"{REPO_API}/releases/tags/{tag}"],
        env=clean_env(), capture_output=True, text=True,
    )
    try:
        rel = json.loads(existing.stdout)
    except Exception:
        rel = {}

    body_json = json.dumps({
        "tag_name": tag,
        "target_commitish": "main",
        "name": release_title,
        "body": notes,
        "draft": False,
        "prerelease": False,
    }, ensure_ascii=False)

    # 写入 UTF-8 JSON 临时文件后用 --data-binary @file 发送，避免 Windows 命令行中文乱码
    tmp_json = OUT_DIR / ".release_payload.json"
    tmp_json.write_text(body_json, encoding="utf-8")
    try:
        if rel.get("id"):
            release = curl_api([
                "-X", "PATCH", "-H", "Content-Type: application/json; charset=utf-8",
                "--data-binary", f"@{tmp_json}", f"{REPO_API}/releases/{rel['id']}",
            ], token)
        else:
            release = curl_api([
                "-X", "POST", "-H", "Content-Type: application/json; charset=utf-8",
                "--data-binary", f"@{tmp_json}", f"{REPO_API}/releases",
            ], token)
    finally:
        tmp_json.unlink(missing_ok=True)

    release_id = release["id"]
    html_url = release["html_url"]
    print(f"[Release] {release['tag_name']} -> {html_url}")

    # 同名资产先删后传，保证幂等更新
    assets = curl_api([f"{REPO_API}/releases/{release_id}/assets"], token)
    for f in (win_exe, apk_file, OUT_DIR / "SHA256SUMS.txt"):
        if not f or not pathlib.Path(f).exists():
            continue
        f = pathlib.Path(f)
        for old in assets:
            if old.get("name") == f.name:
                curl_api(["-X", "DELETE", f"{REPO_API}/releases/assets/{old['id']}"], token)
        url = f"https://uploads.github.com/repos/{REPO_OWNER}/{REPO_NAME}/releases/{release_id}/assets?name={urllib.parse.quote(f.name)}"
        upload = subprocess.run([
            "curl.exe", "--ssl-no-revoke", "-sS", "--fail-with-body",
            "-H", f"Authorization: Bearer {token}",
            "-H", "Content-Type: application/octet-stream",
            "-X", "POST", "--data-binary", f"@{f}", url,
        ], env=clean_env(), capture_output=True, text=True)
        if upload.returncode != 0:
            raise RuntimeError(f"上传资产失败 {f.name}：{upload.stderr or upload.stdout}")
        info = json.loads(upload.stdout)
        print(f"[已上传] {info['name']} ({info['size']} bytes) -> {info['browser_download_url']}")

    return html_url


def main():
    parser = argparse.ArgumentParser(description="WA+ 双端打包与 GitHub Release 发布")
    parser.add_argument("--platform", choices=["all", "windows", "android"], default="all")
    parser.add_argument("--version", default=None, help="版本号（默认读取根 CMakeLists PROJECT_VERSION）")
    parser.add_argument("--version-code", default="4", help="安卓 versionCode（默认 4，每次发布需递增）")
    parser.add_argument("--publish", action="store_true", help="打包后创建/更新 GitHub Release 并上传安装包")
    parser.add_argument("--notes-file", default=None, help="Release 发布说明 Markdown 文件路径")
    parser.add_argument("--title", default=None, help="Release 标题")
    args = parser.parse_args()

    version = args.version or read_version()
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    win_exe = apk_file = None
    if args.platform in ("all", "windows"):
        win_exe = package_windows(version)
    if args.platform in ("all", "android"):
        apk_file = package_android(version, args.version_code)

    checksum_lines = []
    for f in sorted(OUT_DIR.glob(f"WA_Plus_v{version}_*")):
        if f.is_file() and f.suffix.lower() in (".exe", ".apk"):
            checksum_lines.append(f"{sha256_of(f)}  {f.name}")
    sums_file = OUT_DIR / "SHA256SUMS.txt"
    sums_file.write_text("\n".join(checksum_lines) + "\n", encoding="utf-8")
    print("[SHA256]\n" + "\n".join(checksum_lines))

    if args.publish:
        if not (win_exe and apk_file):
            raise RuntimeError("--publish 需使用 --platform all，确保 Release 同时包含双端安装包")
        notes = pathlib.Path(args.notes_file).read_text(encoding="utf-8") if args.notes_file else (
            f"## WA+ v{version}\n\nWindows 与 Android 双端正式版发布。下载对应平台的安装包即可。\n"
        )
        publish_release(version, win_exe, apk_file, notes, args.title)


if __name__ == "__main__":
    main()
