# WA+ Android（Android_App）

WA+ 的安卓端主程序，基于 **Qt 6.8.3 for Android（C++ / Qt Quick QML）** 开发。与 Windows 端的 `Windows_App/` 共用同一仓库，业务数据层通过显式引用 `Windows_App/Function/` 中的跨平台子集实现复用；UI 参考主流手机 App 布局在手机上重新实现（Ela 为 Qt Widgets 桌面组件库，不直接用于安卓 QML），手柄控制台为独立全屏横屏 HUD。

## 当前进度

持续开发中（已按授权自行构建并部署真机验证）。

- ✅ 通信助手：TCP 客户端、TCP 服务端、UDP、**蓝牙（经典 SPP / RFCOMM，复用 `Ywa_BluetoothManager`，支持搜索设备点击连接与手动输入 MAC「地址连接」）**；通信页与调试页共用同一连接（`CommConfigPanel`）；文本 / HEX 显示、累计接收字节、发送、循环发送（间隔可调）、清空；TCP/UDP 默认本机 IP + 8080 端口（TCP 服务端监听地址默认 `0.0.0.0`）并支持刷新 IP。
- ✅ 链路状态与发送可靠性：`commBridge.canSend` 区分“可直接发送”（绿灯）与“TCP 服务端已监听但 0 客户端接入”（琥珀色灯、提示等待客户端）；连接面板地址 / 端口参数在点击连接、切换协议、收起参数时强制写回（解决手机软键盘下 `editingFinished` 未触发导致改端口未生效）；编辑抽屉间隔 / 最小最大 / 步长保存时直接读取输入框文本；`BottomSheet` 高度限制在状态栏安全区内。
- ✅ 调试页：顶部直接选择通信协议并连接；FireWater / KeyValue 数据解析；三段子页签（波形 / 控件 / 解析）；多通道实时波形（`WaveformItem` 自绘，**默认不绑定通道**，点选通道胶囊即绑定 / 取消绑定接收数据通道与本地回显通道）；按键控件支持自定义按下指令、松开指令、按住持续发送开关与间隔（`HoldButton` 长按接管触摸，不被外层滚动抢手势，按住期间按间隔持续重发按下指令、松开发送松开指令）；滑动条支持范围 / 步长 / 浮点 / 占位符；本地回显通道；控件配置本地 JSON 持久化。连接断开或切换协议时自动 `releaseAllInputs()` 停止所有按住 / 轮盘重发定时器。
- ✅ 手柄控制台（**全屏横屏独立界面**，调试页入口卡片进入）：仿手机游戏 HUD 的深色面板，进入时通过 `Ywa_MobileSystem` 请求传感器横屏 + 沉浸式隐藏系统栏，左上角「返回」或系统返回键恢复；顶栏内置当前协议与连接状态胶囊（`canSend` / 等待客户端 / 未连接实时可见）；左下角虚拟轮盘 + 可自定义指令的技能按钮**采用 `MultiPointTouchArea`（`mouseEnabled: false`）多点触控**，支持**一手推轮盘、另一只手同时点按多个技能**互不抢占（技能后端为每个按住按钮独立定时器与松开指令，不再单键互斥）；轮盘按住时**拖动即时补发（25ms 节流）+ 按间隔持续发送**实时位置，松开发送松开指令；占位符支持 `%1` 角度 / `%2` 力度 / `%3` X / `%4` Y / `%5` 当前按住技能序号（如 `1+2`，无按住为 `0`），模板如 `%1,%2,%5` 或 `J:%3,%4,K:%5` 可让接收端在单帧内同时拿到遥杆与技能状态（技能按下 / 松开瞬间也会立即补发一帧遥杆组合帧）；「编辑」布局模式下可拖动技能按钮调整位置、点按轮盘或技能在横屏底部抽屉编辑指令、添加 / 删除技能（进入编辑模式自动释放按住的控件），配置独立保存在 `debug_gamepad.json`。
- ✅ 界面适配：Android 15+ edge-to-edge 下通过 `Ywa_MobileSystem`（WindowInsets）读取状态栏 / 手势导航栏真实高度，页面顶部与底部导航自动留出安全间距；底部悬浮胶囊导航 + SwipeView 左右滑动切页；横屏手柄 HUD 按 `DisplayCutout` 左右安全区避让刘海 / 挖孔。
- ✅ 账号：本地多账号注册 / 登录 / 记住登录状态 / 编辑昵称与签名 / 退出登录 / **从系统相册选择头像（读取 Android content:// 与本地文件，居中裁剪 256×256）**；数据保存在应用私有目录（accounts.json + avatars/）。
- ✅ 设置：账号卡片、**用户使用手册（上下位机 C 语言协议）**、深浅模式（Ela 浅色 / 深色配色）、版本信息、清空本地数据（同时清理账号头像、调试控件、手柄面板、波形通道绑定、接收缓存）。
  - 手册按通讯方向分为**两大类**：①「接收 · 解析手机端指令（手机 → 下位机）」与 ②「发送 · 上传数据到上位机（下位机 → 手机 / PC）」，每类各 4 个子页签（速查 + 3 份可复制代码），共 6 份 `Ywa` 前缀 C 例程，统一 Doxygen 风格详细注释。
  - 接收类逐条对应手机端实际指令与占位符（`%1`~`%5`），推荐模板 `K:1 / K:0`、`S:%1`、`J:%3,%4,%5`；发送类对应调试页「FireWater 多通道」与「KeyValue 键值对」两种解析格式（`Ywa:v0,v1,...\r\n` / `ch0=v0,ch1=v1,...\r\n`），提供周期上传调度与合法性校验。
  - 模板存放在 `resources/manual/Ywa_Protocol*.c`，经 `resources.qrc` 内置，通过 `settingsBridge.manualCode(key)` 白名单读取并支持**一键复制到系统剪贴板**（`settingsBridge.copyText`），真机已验证两大类切换、各页签显示与复制提示。
- ✅ 图标与个性化资源：仅由 `Windows_App/Resource/MyLogo/WA.ico`、`WAjpg.jpg` 派生（启动图标 5 种密度 PNG + 自适应图标前景，应用内 Logo / 默认头像）。
- ⏳ 后续计划：实时视频流（摄像头收发画面 / 语音）、实时视觉识别（端侧推理替换桌面 Python）、YOLO 训练 / 数据集制作、3D 视图、USB-OTG 串口等继续按阶段迁移。

## 真机调试功能验证（已实测通过）

在一台 Android 真机（arm64-v8a，Qt 6.8.3 Debug 构建）上，对四种协议逐一在“连接成功”状态下验证了通信页、调试页与全屏横屏手柄：

| 验证项 | TCP 客户端 | TCP 服务端 | UDP | 蓝牙（经典 SPP） |
| --- | --- | --- | --- | --- |
| 电脑发 FireWater 驱动波形绘制 | ✅ | ✅ | ✅ | ✅ |
| 通道胶囊点选绑定 / 取消与本地回显曲线同屏 | ✅ | — | — | ✅ |
| 固定按键短按（按下指令 + 松开指令） | ✅ | ✅ | ✅ | ✅ |
| 固定按键长按按间隔持续重发 + 松开停发 | ✅ | ✅ | ✅ | ✅ |
| 滑动条拖动发送数值指令 | ✅ | ✅ | — | ✅ |
| 手柄轮盘持续输出 + 松开回零且松手零残留 | ✅ | ✅ | ✅ | ✅ |
| 技能按钮按住重发 / 短按与松开指令 | ✅ | ✅ | ✅ | ✅ |
| 多指并发：按住轮盘同时按多个技能（含双技能重叠） | ✅（另 UDP 已验证） | — | ✅ | — |

其它已验证细节：

- TCP 服务端默认监听 `0.0.0.0`；无客户端时显示琥珀灯与「监听端口 xxx · 等待客户端」（`canSend=false`），电脑接入后变为绿灯「1 个客户端已接入」（`canSend=true`）并收到控件指令；手柄顶栏状态胶囊同步显示 `TCP服务端 · 等客户端` / `TCP服务端 · 已接入`。
- 蓝牙支持搜索设备点击连接与手动 MAC「地址连接」；完成系统配对后双向收发正常，异常断开后手机状态立即复位、`releaseAllInputs()` 停止所有按住定时器，无需重启 App 即可重新连接。
- 编辑控件抽屉在弹出软键盘时顶栏始终保持在状态栏安全区下方；修改参数后不收键盘直接点「连接 / 打开」即可生效。
- 手柄多指联调通过（使用 `app_process` + `InputManagerGlobal.injectInputEvent` 注入真实多指 `MotionEvent` 模拟多根手指）：TCP 客户端下手指 1 持续推轮盘至 `45,92`（角度 45°、力度 92%），手指 2 按技能 1、技能 2 以及双技能同时按住时轮盘数据持续不中断，电脑端同时收到 `'2','1'` 交错重发与各自松开指令；组合帧模板下电脑端按时间轴精确收到 `K:0 → K:1 → K:1+2 → K:1 → K:0`；UDP 下多指并发与按住输入时点「返回」自动释放（`releaseAllInputs`）亦全部验证通过。

## 目录结构

```text
Android_App/
├─ CMakeLists.txt              独立 CMake 工程（project(WA_Mobile)，不改 Windows 顶层构建）
├─ README.md                   安卓端说明与进度
├─ resources.qrc               QML 与图标资源清单
├─ android/
│  ├─ AndroidManifest.xml      包名 com.ywacode.waplus，网络与蓝牙（Android 12+ 附近设备）权限
│  └─ res/                     自适应图标 / 各密度 mipmap / 颜色 / FileProvider 配置
├─ resources/icons/            WAjpg.jpg、WA.ico（拷贝自 Windows_App/Resource/MyLogo）
├─ resources/manual/           Ywa 前缀 C 协议例程（RxControls / RxGamepad / RxFull / TxFireWater / TxKeyValue / TxFull，供手册一键复制）
├─ scripts/
│  └─ package_release.py       一键 Release 签名 APK 打包脚本（自动签名、验签与图标关联）
└─ src/
   ├─ main.cpp                 入口：创建通信 / 调试 / 设置 / 账号 / 系统安全区桥接对象并注入 QML 上下文
   ├─ bridge/
   │  ├─ Ywa_MobileComm.*      通信桥接（封装 TCP 客户端 / TCP 服务端 / UDP / 蓝牙共享类）
   │  ├─ Ywa_MobileDebug.*     调试桥接（解析引擎 / 控件模型 / 手柄轮盘与技能按钮 / 松开指令 / 回显 / 波形绑定 / JSON 持久化）
   │  ├─ Ywa_MobileSettings.*  设置桥接（深浅模式 / 版本 / 清空本地数据）
   │  ├─ Ywa_MobileAccount.*   账号桥接（本地注册登录 / 资料 / 相册头像读取与裁剪）
   │  └─ Ywa_MobileSystem.*    系统桥接（WindowInsets 安全区 / 挖孔避让；手柄横屏 + 沉浸式全屏的 JNI 屏幕方向控制）
   ├─ items/
   │  └─ Ywa_MobileWaveformItem.*  QQuickPaintedItem 波形绘制控件
   └─ qml/
      ├─ Theme.qml             Ela 浅色 / 深色配色令牌
      ├─ ElaButton.qml         按 ElaPushButton 风格自绘的按钮
      ├─ ElaTextField.qml      按 ElaLineEdit 风格自绘的输入框
      ├─ ElaSwitch.qml         开关组件
      ├─ HoldButton.qml        长按型按钮（调试按键 / 手柄技能共用，长按期间不被外层滑动抢手势）
      ├─ AppIcon.qml           自绘矢量图标（QtQuick.Shapes + PathSvg，跟随主题色）
      ├─ PillChip.qml          胶囊标签 / 筛选芯片
      ├─ IconButton.qml        圆形图标按钮
      ├─ BottomSheet.qml       底部抽屉（编辑 / 登录 / 确认弹层）
      ├─ ManualCodeBlock.qml   用户手册 C 代码卡片（滚动查看 + 一键复制）
      ├─ CommConfigPanel.qml   可折叠连接卡片（协议胶囊 / 状态 / 参数 / 蓝牙设备列表，通信页与调试页共用）
      ├─ GamepadPad.qml        手柄控制台（全屏横屏 HUD：虚拟轮盘 + 可拖动技能按钮 + 布局模式 + 横屏编辑抽屉）
      ├─ Main.qml              主窗口：无顶栏、按系统安全区留白，SwipeView 左右滑动 + 底部悬浮胶囊导航；手柄全屏横屏覆盖层与进入 / 退出
      ├─ CommPage.qml          通信页（顶部连接卡 + 聊天式接收区 + 底部输入栏）
      ├─ DebugPage.qml         调试页（手柄全屏入口 + 子页签：波形 / 控件 / 解析；通道胶囊绑定；FAB + 底部抽屉）
      └─ SettingsPage.qml      设置页（账号资料卡 + 列表式设置 + 底部抽屉登录 / 资料 / 清空确认）
```

## 数据流与复用边界

- **直接复用（显式列在 `Android_App/CMakeLists.txt`）**：
  - `Windows_App/Function/Ywa_TcpClientManager.*`
  - `Windows_App/Function/Ywa_TcpServerManager.*`
  - `Windows_App/Function/Ywa_UdpManager.*`（经 `Ywa_CameraStreamManager.h` 间接使用 `YwaMedia` 内联函数，需链接 `Qt6::Multimedia`）
  - `Windows_App/Function/Ywa_DebugDataEngine.*`
  - `Windows_App/Function/Ywa_BluetoothManager.*`（经典蓝牙 SPP / RFCOMM）
- **行为对齐桌面端**：
  - 接收显示：字符按 UTF-8 解码、不可见字符转 `\xNN`；HEX 每行 16 字节大写，与 `Ywa_PageCommBase` 一致。
  - 发送文本：UTF-8 + 追加 `\r\n`；调试命令支持 `\n \r \t` 转义，滑动条支持 `%1` / `%` 实时数值占位符，按键按住按间隔持续发送并回显 1/0，与 `Ywa_DebugWidget` 一致。
- **通信与调试联动**：`commBridge.dataReceivedRaw` → `debugBridge.feedData`（解析引擎）；`debugBridge.sendRequested` → `commBridge.sendBytes`（当前协议连接）。
- **未引用桌面专属类**：串口、文件关联、3D 视图、视觉训练脚本 / 桌面 Python 推理、配置目录迁移等。

## 图标资源约定

- 安卓启动图标与自适应图标前景由 `WAjpg.jpg` 生成（`res/mipmap-*/ic_launcher*.png`、`res/mipmap-anydpi-v26/ic_launcher.xml`）。
- 应用内 Logo / 品牌图使用 `qrc:/icons/WAjpg.jpg`；`WA.ico` 同步保留在资源中作为原始图标来源。不使用其它图片替代。

## 构建步骤（Qt for Android，全部工具链放 D 盘）

本机默认路径（如你的目录不同，请对应修改参数）：

- Qt for Android 套件：`D:/FuckingApp/Qt/6.8.3/android_arm64_v8a`
- Qt 主机套件（交叉编译辅助）：`D:/FuckingApp/Qt/6.8.3/msvc2022_64`
- Android SDK：`D:/FuckingApp/Android/Sdk`（NDK：`D:/FuckingApp/Android/Sdk/ndk/26.1.10909125`）
- JDK：`D:/FuckingApp/Java`；Gradle 缓存：`D:/FuckingApp/Android/gradle-home`

命令行示例（环境变量同样只指向 D 盘）：

```bash
export JAVA_HOME=D:/FuckingApp/Java
export ANDROID_SDK_ROOT=D:/FuckingApp/Android/Sdk
export ANDROID_NDK_ROOT=D:/FuckingApp/Android/Sdk/ndk/26.1.10909125
export GRADLE_USER_HOME=D:/FuckingApp/Android/gradle-home

D:/FuckingApp/Qt/6.8.3/android_arm64_v8a/bin/qt-cmake \
  -S Android_App -B Android_App/out/build/android-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DQT_ROOT=D:/FuckingApp/Qt/6.8.3/android_arm64_v8a \
  -DQT_HOST_PATH=D:/FuckingApp/Qt/6.8.3/msvc2022_64

D:/FuckingApp/Qt/6.8.3/android_arm64_v8a/bin/qt-cmake --build Android_App/out/build/android-release
```

也可以用 Qt Creator 打开 `Android_App/CMakeLists.txt`，选择 Android Qt 6.8.3 (arm64-v8a) 套件构建并部署到真机（需开启开发者选项与 USB 调试）。构建产出（`build/`、`out/`、`android-build*/`、`.gradle/`、`*.apk` 等）已在根目录 `.gitignore` 中忽略。

## 发布签名打包（Release APK，专注国内平台上架）

发布给用户或上架应用商店必须使用 **Release 构建 + 自有证书签名**，不能使用默认 debug 签名。仅产出 APK（不做 AAB）。

### 一键脚本（推荐）

```bash
# 打国内应用市场 / 直接安装分发的 arm64-v8a 签名 APK
python Android_App/scripts/package_release.py --version-code 1 --version-name 0.1.0
```

- 脚本自动配置 NDK / Qt / JDK 环境，调用 Qt 6.8 `androiddeployqt --release --sign`（内部执行 Gradle `assembleRelease` 并使用 `apksigner` 完成 v2/v3 签名），自动用 `apksigner` 验签。
- 成品统一输出到 `Android_App/bin/`（已 gitignore，方便直接找到）：
  - `WA_Plus_v<versionName>_<ABI>_release.apk`（如 `WA_Plus_v0.1.0_arm64-v8a_release.apk`，国内商店、直接发给别人安装）
- 脚本同时支持 `--abi armeabi-v7a`（需对应 Qt android_armv7 套件）、`-j` 并行数、`--no-file-icon`（不改 Windows 文件图标关联）。
- 打包完成后自动将当前用户的 Windows `.apk` 文件图标关联为 `Android_App/resources/icons/WA.ico`（通过 `HKCU\Software\Classes\.apk` + `SHChangeNotify` 刷新），使电脑里看到的 APK 文件图标与软件图标、手机桌面启动图标保持一致；应用内 `application-label` 为 `WA+`。

### 签名证书与密码（务必离线备份！）

- 证书库：`Android_App/android/keystore/wa_plus_release.jks`（别名 `wa_plus`，RSA 4096，有效期 100 年，JKS）
- 密码配置：`Android_App/android/keystore/signing.properties`（`storeFile / storePassword / keyAlias / keyPassword`）
- 两者连同整个 `Android_App/android/keystore/` 目录均已加入根目录 `.gitignore`，不会被提交或推送到 GitHub。
- **重要**：同一应用后续所有版本都必须用这同一枚证书签名。证书或密码丢失将导致无法覆盖更新已发布版本、无法上架更新，请务必把 `.jks` 文件和密码抄录/备份到 U 盘或私密网盘。
- 若本机已安装 debug 版（包名同为 `com.ywacode.waplus` 但使用 debug.keystore 签名），直接安装正式版会报签名冲突，需先卸载 debug 版（会清除本机调试与手柄布局数据），建议直接用另一台手机或先备份数据。

### 上架前参数与注意事项

- 包名：`com.ywacode.waplus`（上架后不可修改）；应用名：`WA+`；图标：自适应 `ic_launcher`（源自 `WAjpg.jpg`）。
- 最低系统：Android 8.0（minSdk 26）；目标系统：Android 15（targetSdk 35）。当前 ABI 为 `arm64-v8a`（覆盖绝大多数在用手机）。
- `versionCode`：正整数，每次提交应用商店新版本都必须递增（`--version-code`）；`versionName`：给用户看的版本字符串（`--version-name`），也可在 CMake 用 `QT_ANDROID_VERSION_CODE` / `QT_ANDROID_VERSION_NAME` 缓存变量指定。
- 上架国内商店通常还需：工信部 App 备案号、软著（视商店要求）、隐私政策 URL 及权限用途说明（蓝牙/附近设备权限）。

## 协作约定

- 推送 GitHub 需等用户明确通知；日常以本地 git 提交记录版本，便于回退。
- Windows 根 `README.md` 与本 README 同步维护结构、功能与进度。
