# WA+

WA+ 是一款基于 **Qt 6.8.3（C++ / Widgets）** 与 **ElaWidgetTools** 组件库开发的 Windows 桌面工具软件，面向串口 / 网络通信调试、实时视觉识别与 YOLO 模型训练等场景，采用前后端分离的页面与数据层结构。

## 功能概览

### 通信助手
- 支持 **串口、TCP 客户端、TCP 服务端、UDP、蓝牙** 五种通信方式，各自提供配置页、通信面板与调试页。
- TCP 客户端 / TCP 服务端 / UDP 提供独立的**实时视频流**页面，可发送和接收本机摄像头画面；调试页内提供「流媒体」控件（串口、蓝牙调试页不显示）。
- 配置页与通信面板共享同一条连接，支持在任意一处打开 / 关闭连接并保持状态同步。

### 调试界面
- 控件箱提供 **波形图、按键、滑动条、3D 视图、流媒体** 控件，可拖入标签页、底部控件区或右侧控件区。
- 支持拖动、边缘缩放、跨区域移动、Del 删除，以及右键「填充」中间 / 下边 / 右边并随区域尺寸自适应。
- 按键 / 滑动条支持自定义发送命令格式、绑定按键、本地回显通道、数据类型、范围与步长。
- 波形图支持多通道绑定、通道显隐、缩放追踪与填充颜色；3D 视图支持导入 `.glb` / `.obj` 模型并切换皮肤。
- **调试配置保存与导入导出**：
  - 「保存控件」把当前调试布局保存到当前登录账号，之后修改自动保存、下次登录自动恢复；未登录时提示保存无效。
  - 「导出配置」生成专属加密格式 **`.yb`**，包含标签页、控件区、控件位置尺寸与填充状态、发送命令、绑定、回显通道、3D 皮肤与通道、流媒体参数、独立浮动标签页窗口等全部细节。
  - 「导入配置」仅接受本软件导出的 `.yb` 文件，恢复后与导出时布局一致。

### 视觉识别
- **实时视觉识别**：调用本地摄像头，加载外部 YOLO 模型进行异步推理；支持多目标彩色框显示、按目标过滤显示、为每个目标配置发送指令（串口 / TCP / UDP）、实时帧率显示，以及分辨率、帧率、画质、推理尺寸、置信度等参数调节。
- **yolo模型训练**：
  - 模型训练：选择数据集、基础模型、保存目录、模型名称、轮数、图像尺寸、批次，并可选 CPU / GPU 训练设备；支持导出模型与自动登记到视觉模型库。
  - 数据集制作：树状图浏览图片、画框标注（支持滚轮缩放、平移、拖动手柄调整标注框大小、右键改类 / 删除）、视频转图片集、生成专属加密格式 **`.ywa`** 数据集。
  - 辅助标注：根据已有人工标注自动补全未标注图片，并通过进度弹窗展示过程；不会改动人工标注及人工修改过的标注。

### 设置
- **外观与交互**：主窗口绘制设置（Normal / Pixmap / Movie）、窗口效果（Normal / ElaMica / Mica / Mica-Alt / Acrylic）、导航栏模式（Minimum / Compact / Maximum / Auto）、堆栈切换模式（None / Popup / Scale / Flip / Blur），默认 Movie / Normal / Auto / Scale，选择立即生效并持久化。
- **存储路径**：缓存目录（`config`）、图片目录（`image`）、视频目录（`video`）、模型目录（`model`）、视觉模型目录（`vision`）可查看与更改，更改时自动迁移旧目录内容。
- **数据清理**：支持「清空模型数据」（仅清空视觉模型目录）与「清空本地记录」（清空账号、配置与本地数据并恢复默认路径）。

### 其他
- 本地账号注册 / 登录、头像选择与裁剪、浅色 / 深色主题切换并记忆。
- 为 `.yb`、`.ywa` 文件注册默认图标（使用程序内嵌的 `WA.ico`）。

## 目录结构

```text
WA+/
├─ CMakeLists.txt              顶层 CMake 配置
├─ Lcoalsource/                ElaWidgetTools 组件库（本地源码）
├─ Windows_App/
│  ├─ main.cpp                 程序入口
│  ├─ mainwindow.h/.cpp        主窗口与导航结构
│  ├─ Function/                业务与数据层（配置、通信、视觉、调试引擎、加密、文件关联等）
│  ├─ Page/                    各功能页面与自定义控件
│  ├─ Resource/                3D 资源、YOLO 驱动脚本、Logo 等
│  ├─ Logo.rc                  程序图标资源
│  └─ YwaResource.qrc          应用资源清单
├─ Android_App/                安卓端工程（Qt for Android + Qt Quick，通信 / 调试 / 设置 / 全屏横屏手柄控制台）
├─ bin/                        构建输出与运行时目录（不纳入版本控制）
└─ out/                        CMake 构建中间目录（不纳入版本控制）
```

安卓端的功能进度、目录结构、构建步骤与发布签名打包（APK / AAB）见 [`Android_App/README.md`](Android_App/README.md)。

## 运行环境与依赖

- **系统**：Windows 10 / 11 64 位
- **Qt**：Qt 6.8.3 MSVC 2022 64-bit，需包含以下模块：
  - Core、Gui、Widgets
  - SerialPort、Network、Multimedia、Bluetooth
  - WebEngineWidgets（可选，用于 3D 视图的 WebEngine 渲染）
- **编译器 / 构建工具**：Visual Studio 2022（MSVC）、CMake ≥ 3.21、Ninja（或 Visual Studio 生成器）
- **Python 与视觉推理（可选，用于 YOLO 相关功能）**：
  - Python 3.13 环境（默认路径 `D:/FuckingApp/Python_exe_v3.13/python.exe`）
  - Ultralytics 源码（默认路径 `D:/FuckingApp/yolo26/ultralytics-main`）
  - 基础权重（如 `yolo26n.pt`）
  - 需要 GPU 训练时安装对应 CUDA 版本的 PyTorch

> 上述 Python、Ultralytics 与权重路径目前在 C++ 代码中按默认路径解析，如本机目录不同，请修改 `Ywa_ExternalVision.cpp`、`Ywa_PageVisionModels.cpp`、`Ywa_DatasetMaker.cpp` 中对应的路径解析逻辑。

## 构建步骤

```bash
cmake -S . -B out/build/x64-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DQT_ROOT=D:/FuckingApp/Qt/6.8.3/msvc2022_64

cmake --build out/build/x64-release
```

- 也可以通过 `QTDIR` 环境变量指定 Qt 套件目录。
- 生成的可执行程序输出到 `bin/WA+.exe`，`ElaWidgetTools.dll` 等动态库同样输出到 `bin/`。
- 发布时需保证 Qt 运行库及插件、QtWebEngine 相关资源、`bin/3d`、`bin/yolo` 等目录与可执行文件一起分发。

## 配置与数据文件

- 配置文件：`<安装目录>/config/ywa_config.json`（记录窗口尺寸、主题、外观设置、存储路径、账号会话等）。
- 视觉模型库：`<视觉模型目录>/vision_models.json`。
- 调试配置：`.yb`（本软件专属加密格式）。
- 数据集：`.ywa`（本软件专属加密格式）。

## 许可

本项目采用 MIT License，详见根目录 `LICENSE.txt`。
