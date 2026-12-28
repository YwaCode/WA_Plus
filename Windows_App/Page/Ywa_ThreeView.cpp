#include "Ywa_ThreeView.h"

#include "Ywa_ConfigManager.h"

#include "ElaTheme.h"

#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>

#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>
#endif

namespace
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
/**
 * @brief 定制 WebEngine 视图：接管页面内右键（不显示 WebEngine 默认菜单），
 *        通过回调通知外层 3D 控件弹出统一属性菜单
 */
class Ywa_WebEngineView : public QWebEngineView
{
public:
    explicit Ywa_WebEngineView(QWidget* parent = nullptr)
        : QWebEngineView(parent)
    {
    }

    std::function<void(const QPoint&)> contextMenuHandler;

protected:
    void contextMenuEvent(QContextMenuEvent* event) override
    {
        if (contextMenuHandler)
        {
            contextMenuHandler(event->globalPos());
        }
        event->accept();
    }
};
#endif

// 页面主体：Three.js 场景与模型（由下方 three.min.js 提供全局 THREE）
const char* kSceneHead = R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8">
<style>
html,body{margin:0;height:100%;overflow:hidden;background:#0f1420;}
#tip{position:fixed;left:12px;bottom:8px;color:#9fb0c8;font:12px "Microsoft YaHei",sans-serif;pointer-events:none;}
</style></head><body>
<div id="tip">拖动旋转视角 · 滚轮缩放 · 数据前 3 个通道对应 X / Y / Z 轴角度（度）</div>
<script>
)HTML";

const char* kSceneBody = R"HTML(
<script>
if (typeof THREE === 'undefined') {
  document.body.innerHTML = '<div style="color:#9fb0c8;font:14px sans-serif;padding:24px;">Three.js 加载失败：请确认 bin/3d/three.min.js 文件完整</div>';
} else {
  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x0f1420);
  const camera = new THREE.PerspectiveCamera(45, window.innerWidth / Math.max(1, window.innerHeight), 0.1, 1000);
  const renderer = new THREE.WebGLRenderer({ antialias: true });
  renderer.setPixelRatio(window.devicePixelRatio || 1);
  renderer.setSize(window.innerWidth, window.innerHeight);
  document.body.appendChild(renderer.domElement);

  scene.add(new THREE.AmbientLight(0xffffff, 0.75));
  const dirLight = new THREE.DirectionalLight(0xffffff, 0.85);
  dirLight.position.set(5, 8, 6);
  scene.add(dirLight);

  // 主题自适应：深色 / 浅色背景与网格配色，由 Qt 侧调用 window.setTheme(dark) 切换
  let grid = null;
  function applyTheme(dark) {
    scene.background = new THREE.Color(dark ? 0x0f1420 : 0xf5f7fb);
    if (grid) {
      scene.remove(grid);
      if (grid.geometry) { grid.geometry.dispose(); }
      if (grid.material) {
        if (Array.isArray(grid.material)) { grid.material.forEach(function (m) { m.dispose(); }); }
        else { grid.material.dispose(); }
      }
    }
    grid = new THREE.GridHelper(12, 12, dark ? 0x2a3a55 : 0xc3cfdf, dark ? 0x1c2838 : 0xe4eaf3);
    scene.add(grid);
    const tipEl = document.getElementById('tip');
    if (tipEl) { tipEl.style.color = dark ? '#9fb0c8' : '#5b6b82'; }
  }
  applyTheme(true);
  window.setTheme = function (dark) { applyTheme(!!dark); };

  // 模型容器：默认模型（奶蛙，bin/3d/奶蛙.glb）由 Qt 侧在页面加载完成后加载显示，
  // 这里不再内置飞机模型，只保留空容器供 replaceModel 装入模型
  const model = new THREE.Group();
  scene.add(model);

  // 固定坐标轴：红 X / 绿 Y / 蓝 Z
  const axes = new THREE.AxesHelper(2.4);
  axes.position.set(0, 0.05, 0);
  scene.add(axes);

  // 相机轨道控制（鼠标拖动旋转视角，滚轮缩放）
  let camTheta = 0.9;
  let camPhi = 1.1;
  let camRadius = 8;
  function updateCamera() {
    camera.position.set(
      camRadius * Math.sin(camPhi) * Math.sin(camTheta),
      camRadius * Math.cos(camPhi),
      camRadius * Math.sin(camPhi) * Math.cos(camTheta));
    camera.lookAt(0, 0, 0);
  }
  updateCamera();

  let dragging = false;
  let lastX = 0;
  let lastY = 0;
  const canvas = renderer.domElement;
  canvas.addEventListener('pointerdown', function (e) {
    dragging = true;
    lastX = e.clientX;
    lastY = e.clientY;
    if (canvas.setPointerCapture) { canvas.setPointerCapture(e.pointerId); }
  });
  canvas.addEventListener('pointerup', function () { dragging = false; });
  canvas.addEventListener('pointermove', function (e) {
    if (!dragging) { return; }
    const dx = e.clientX - lastX;
    const dy = e.clientY - lastY;
    lastX = e.clientX;
    lastY = e.clientY;
    camTheta -= dx * 0.008;
    camPhi = Math.max(0.15, Math.min(Math.PI - 0.15, camPhi - dy * 0.008));
    updateCamera();
  });
  canvas.addEventListener('wheel', function (e) {
    e.preventDefault();
    camRadius = Math.max(3, Math.min(30, camRadius * (e.deltaY > 0 ? 1.1 : 0.9)));
    updateCamera();
  }, { passive: false });
  window.addEventListener('resize', function () {
    camera.aspect = window.innerWidth / Math.max(1, window.innerHeight);
    camera.updateProjectionMatrix();
    renderer.setSize(window.innerWidth, window.innerHeight);
  });

  // 供 Qt 调用：设置三轴旋转角度（度）
  window.setAngles = function (xDeg, yDeg, zDeg) {
    const k = Math.PI / 180;
    model.rotation.set(xDeg * k, yDeg * k, zDeg * k);
  };

  // 供 Qt 调用：按滚轮方向缩放视角（上层透明遮罩接管滚轮后转发）
  window.zoomByWheel = function (deltaY) {
    camRadius = Math.max(3, Math.min(30, camRadius * (deltaY > 0 ? 1.1 : 0.9)));
    updateCamera();
  };

  // 清空当前模型并加入外部导入的模型（自动居中并缩放到合适大小）
  function replaceModel(object) {
    while (model.children.length > 0) {
      model.remove(model.children[0]);
    }
    const box = new THREE.Box3().setFromObject(object);
    const size = box.getSize(new THREE.Vector3());
    const center = box.getCenter(new THREE.Vector3());
    const maxDim = Math.max(size.x, size.y, size.z) || 1;
    const scale = 3.2 / maxDim;
    object.traverse(function (child) {
      if (child.isMesh && child.geometry && !child.geometry.attributes.normal) {
        child.geometry.computeVertexNormals();
      }
    });
    // 用外层 Group 承担缩放，先把模型中心平移到原点，保证居中与缩放同时正确
    const pivot = new THREE.Group();
    object.position.sub(center);
    pivot.add(object);
    pivot.scale.setScalar(scale);
    model.add(pivot);
  }

  // 供 Qt 调用：按扩展名解析并导入外部模型（payload 为文本内容；glb 为 base64）
  window.loadModelFromText = function (ext, payload) {
    try {
      if (ext === 'obj') {
        if (!THREE.OBJLoader) { throw new Error('OBJLoader 未加载'); }
        const group = new THREE.OBJLoader().parse(payload);
        group.traverse(function (child) {
          if (child.isMesh) {
            child.material = new THREE.MeshStandardMaterial({ color: 0x4e9bff, metalness: 0.2, roughness: 0.5 });
          }
        });
        replaceModel(group);
      } else if (ext === 'gltf') {
        if (!THREE.GLTFLoader) { throw new Error('GLTFLoader 未加载'); }
        new THREE.GLTFLoader().parse(payload, '', function (gltf) {
          replaceModel(gltf.scene);
        }, function (err) { console.error('GLTF 加载失败', err); });
      } else if (ext === 'glb') {
        if (!THREE.GLTFLoader) { throw new Error('GLTFLoader 未加载'); }
        const binary = atob(payload);
        const bytes = new Uint8Array(binary.length);
        for (let i = 0; i < binary.length; i++) { bytes[i] = binary.charCodeAt(i); }
        new THREE.GLTFLoader().parse(bytes.buffer, '', function (gltf) {
          replaceModel(gltf.scene);
        }, function (err) { console.error('GLB 加载失败', err); });
      } else if (ext === 'json') {
        const json = JSON.parse(payload);
        const object = new THREE.ObjectLoader().parse(json);
        replaceModel(object);
      } else {
        console.error('不支持的模型格式: ' + ext);
      }
    } catch (err) {
      console.error('模型导入失败', err);
    }
  };

  (function animate() {
    requestAnimationFrame(animate);
    renderer.render(scene, camera);
  })();
}
</script>
</body></html>
)HTML";

/**
 * @brief 读取 three.min.js 与模型加载器（OBJLoader / GLTFLoader），拼出 3D 场景页面 HTML
 * @details 资源缺失时返回空字符串，missingPath 给出缺少的 three.min.js 路径
 */
QString buildSceneHtml(QString* missingPath = nullptr)
{
    // 页面 HTML 只构建一次并缓存，避免每次新建 3D 控件都重复读盘拼接大文件造成卡顿
    static QString cachedHtml;
    if (!cachedHtml.isEmpty())
    {
        return cachedHtml;
    }
    const QString threePath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("3d/three.min.js"));
    QFile threeFile(threePath);
    if (!threeFile.exists() || !threeFile.open(QIODevice::ReadOnly))
    {
        if (missingPath)
        {
            *missingPath = threePath;
        }
        return {};
    }
    const QString threeSource = QString::fromUtf8(threeFile.readAll());
    threeFile.close();

    // 读取可选的模型加载器（OBJLoader / GLTFLoader），存在则一并内嵌到页面
    const QDir resourceDir(QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("3d")));
    QString loaderScripts;
    const QStringList loaderFiles = {QStringLiteral("OBJLoader.js"), QStringLiteral("GLTFLoader.js")};
    for (const QString& loaderFile : loaderFiles)
    {
        QFile loader(resourceDir.filePath(loaderFile));
        if (loader.exists() && loader.open(QIODevice::ReadOnly))
        {
            loaderScripts += QStringLiteral("\n<script>\n") + QString::fromUtf8(loader.readAll())
                + QStringLiteral("\n</script>\n");
            loader.close();
        }
    }

    // 注意：kSceneHead / kSceneBody 含中文 UTF-8 字符，必须按 UTF-8 解码，否则页面提示文字会变成乱码
    cachedHtml = QString::fromUtf8(kSceneHead) + threeSource + QStringLiteral("\n</script>\n")
        + loaderScripts + QString::fromUtf8(kSceneBody);
    return cachedHtml;
}
} // namespace

Ywa_ThreeView::Ywa_ThreeView(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    QString missingPath;
    _html = buildSceneHtml(&missingPath);
    if (_html.isEmpty())
    {
        _placeholder = new QLabel(QStringLiteral("3D 视图缺少 Three.js 资源\n请下载 three.min.js 放到：\n%1").arg(missingPath), this);
        _placeholder->setAlignment(Qt::AlignCenter);
        _placeholder->setWordWrap(true);
        layout->addWidget(_placeholder);
        return;
    }

    // 不隐藏加载：直接创建 WebEngine 视图并显示默认 3D 模型（不做占位块预热 / 隐藏预加载）
    initWebEngine();

    _flushTimer = new QTimer(this);
    _flushTimer->setInterval(16);
    connect(_flushTimer, &QTimer::timeout, this, &Ywa_ThreeView::flushAngles);
    _flushTimer->start();

    // 跟随 Ela 主题深浅切换 3D 背景 / 网格配色与占位块颜色
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) {
        applyPlaceholderTheme();
        applyThemeToPage();
    });
#else
    _placeholder = new QLabel(QStringLiteral("3D 姿态视图未启用\n需要安装 Qt WebEngine 组件并链接 Qt6::WebEngineWidgets（详见交付说明）"), this);
    _placeholder->setAlignment(Qt::AlignCenter);
    _placeholder->setWordWrap(true);
    layout->addWidget(_placeholder);
#endif
}

Ywa_ThreeView::~Ywa_ThreeView() = default;

/**
 * @brief 创建并初始化 WebEngine 视图（延迟到下一轮事件循环执行，加载完成前保持隐藏）
 */
void Ywa_ThreeView::initWebEngine()
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (_webView || _html.isEmpty())
    {
        return;
    }
    auto* webView = new Ywa_WebEngineView(this);
    _webView = webView;
    webView->settings()->setAttribute(QWebEngineSettings::WebGLEnabled, true);
    webView->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    // 页面内右键：不显示 WebEngine 默认菜单，改为通知外层 3D 调试控件弹出统一属性菜单
    // （同时兼容 CustomContextMenu 信号与重写的 contextMenuEvent 两条路径，确保 3D 画面内右键必然生效）
    webView->contextMenuHandler = [this](const QPoint& globalPos) {
        requestContextMenu(globalPos);
    };
    webView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(webView, &QWidget::customContextMenuRequested, this, [this, webView](const QPoint& localPos) {
        requestContextMenu(webView->mapToGlobal(localPos));
    });

    connect(webView, &QWebEngineView::loadFinished, this, [this](bool ok) {
        _pageReady = ok;
        if (!ok)
        {
            return;
        }
        applyThemeToPage();
        if (_placeholder)
        {
            _placeholder->hide();
        }
        if (auto* view = static_cast<QWebEngineView*>(_webView))
        {
            view->show();
        }
        flushAngles();
        if (!_pendingModelPath.isEmpty())
        {
            const QString pendingPath = _pendingModelPath;
            _pendingModelPath.clear();
            loadModelFile(pendingPath);
        }
        else
        {
            // 没有指定模型时，优先按最近导入 / 选用的皮肤显示；没有记录则加载内置默认模型（奶蛙）
            Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
            const QString skin = config->lastModelSkin();
            const QString skinPath = skin.isEmpty() ? QString() : QDir(config->modelDir()).filePath(skin);
            if (!skinPath.isEmpty() && QFileInfo::exists(skinPath))
            {
                loadModelFile(skinPath);
            }
            else
            {
                loadBuiltInDefaultModel();
            }
        }
    });
    if (auto* vboxLayout = qobject_cast<QVBoxLayout*>(this->layout()))
    {
        vboxLayout->addWidget(webView, 1);
    }
    webView->setHtml(_html);
#endif
}

/**
 * @brief 加载内置默认模型（bin/3d/奶蛙.glb）作为 3D 视图的默认展示模型
 */
void Ywa_ThreeView::loadBuiltInDefaultModel()
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (!_pageReady)
    {
        return;
    }
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }
    // 默认模型内容固定，base64 缓存一次避免每次新建 3D 控件都重复编码 13MB 文件
    static QString cachedBase64;
    if (cachedBase64.isEmpty())
    {
        const QString modelPath = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("3d/奶蛙.glb"));
        QFile file(modelPath);
        if (!file.open(QIODevice::ReadOnly))
        {
            return;
        }
        cachedBase64 = QString::fromLatin1(file.readAll().toBase64());
        file.close();
    }
    QJsonArray args;
    args.append(QStringLiteral("glb"));
    args.append(cachedBase64);
    const QByteArray json = QJsonDocument(args).toJson(QJsonDocument::Compact);
    const QString script = QStringLiteral("(function(a){ if (window.loadModelFromText) { window.loadModelFromText(a[0], a[1]); } })(%1);")
                               .arg(QString::fromUtf8(json));
    webView->page()->runJavaScript(script);
    _currentModelName.clear();
#endif
}

/**
 * @brief 把当前 Ela 主题（深色 / 浅色）同步给 Three.js 场景：切换背景与网格黑白配色
 */
void Ywa_ThreeView::applyThemeToPage()
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (!_pageReady)
    {
        return;
    }
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }
    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    webView->page()->runJavaScript(QStringLiteral("if (window.setTheme) { window.setTheme(%1); }")
                                       .arg(dark ? QStringLiteral("true") : QStringLiteral("false")));
#endif
}

/**
 * @brief 加载占位块的深浅主题配色
 */
void Ywa_ThreeView::applyPlaceholderTheme()
{
    if (!_placeholder)
    {
        return;
    }
    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    _placeholder->setStyleSheet(QStringLiteral("QLabel{background-color:%1;color:%2;font-size:13px;}")
                                    .arg(dark ? QStringLiteral("#0f1420") : QStringLiteral("#f5f7fb"),
                                         dark ? QStringLiteral("#9fb0c8") : QStringLiteral("#5b6b82")));
}

void Ywa_ThreeView::setAngles(double xDeg, double yDeg, double zDeg)
{
    _xDeg = xDeg;
    _yDeg = yDeg;
    _zDeg = zDeg;
    _dirty = true;
}

/**
 * @brief 加载外部 3D 模型文件（.obj / .gltf / .glb / .json），在 3D 视图中替换当前模型显示
 */
void Ywa_ThreeView::loadModelFile(const QString& filePath)
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (filePath.isEmpty())
    {
        return;
    }
    if (!_pageReady)
    {
        // 未就绪前（含 WebEngine 视图尚未创建 / 页面仍在加载）也要先把文件复制进模型目录，
        // 记录待加载路径，等页面加载完成后再加载
        Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
        const QString savedName = config->saveModelFile(filePath);
        _pendingModelPath = savedName.isEmpty()
            ? filePath
            : QDir(config->modelDir()).filePath(savedName);
        _currentModelName = QFileInfo(_pendingModelPath).fileName();
        if (!savedName.isEmpty())
        {
            config->setLastModelSkin(_currentModelName);
        }
        return;
    }
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }

    // 先把导入的模型文件复制保存到模型目录（modelDir），再加载“模型目录内”的副本；
    // 这样之后更改模型目录路径（内容自动迁移）或清空本地记录时都能统一管理，不依赖外部原文件。
    Ywa_ConfigManager* config = Ywa_ConfigManager::instance();
    const QString savedName = config->saveModelFile(filePath);
    const QString actualPath = savedName.isEmpty() ? filePath : QDir(config->modelDir()).filePath(savedName);
    _currentModelName = QFileInfo(actualPath).fileName();
    if (!savedName.isEmpty())
    {
        // 记录最近导入 / 选用的皮肤，下次新建 / 拖出 3D 控件时默认显示该模型
        config->setLastModelSkin(_currentModelName);
    }

    QFile file(actualPath);
    if (!file.open(QIODevice::ReadOnly))
    {
        return;
    }
    const QByteArray content = file.readAll();
    file.close();

    const QString suffix = QFileInfo(actualPath).suffix().toLower();
    QJsonArray args;
    args.append(suffix);
    if (suffix == QLatin1String("glb"))
    {
        args.append(QString::fromLatin1(content.toBase64()));
    }
    else
    {
        args.append(QString::fromUtf8(content));
    }
    // 用 JSON 数组序列化参数，避免模型文本里的引号 / 换行破坏 JS 脚本
    const QByteArray json = QJsonDocument(args).toJson(QJsonDocument::Compact);
    const QString script = QStringLiteral("(function(a){ if (window.loadModelFromText) { window.loadModelFromText(a[0], a[1]); } })(%1);")
                               .arg(QString::fromUtf8(json));
    webView->page()->runJavaScript(script);
#else
    Q_UNUSED(filePath);
#endif
}

/**
 * @brief 发出右键请求（同一手势可能同时触发重写的 contextMenuEvent 与 customContextMenuRequested，
 *        250ms 内去重只发一次，避免弹出两个菜单或重入崩溃）
 */
void Ywa_ThreeView::requestContextMenu(const QPoint& globalPos)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - _lastContextMenuMs < 250)
    {
        return;
    }
    _lastContextMenuMs = now;
    Q_EMIT contextMenuRequested(globalPos);
}

/**
 * @brief 鼠标滚轮缩放视角：把滚轮方向转发给页面里的 Three.js 相机
 */
void Ywa_ThreeView::zoomByWheel(int angleDeltaY)
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (!_pageReady)
    {
        return;
    }
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }
    const QString script = QStringLiteral("if (window.zoomByWheel) { window.zoomByWheel(%1); }").arg(angleDeltaY);
    webView->page()->runJavaScript(script);
#else
    Q_UNUSED(angleDeltaY);
#endif
}

/**
 * @brief 恢复默认飞机模型（重新加载初始 HTML 场景）
 */
void Ywa_ThreeView::resetModel()
{
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    if (_html.isEmpty())
    {
        return;
    }
    _currentModelName.clear();
    _pendingModelPath.clear();
    // 恢复默认飞机模型时清空“最近皮肤”记录，之后新拖出的 3D 控件也默认显示飞机
    Ywa_ConfigManager::instance()->setLastModelSkin(QString());
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }
    _pageReady = false;
    webView->setHtml(_html);
#endif
}

/**
 * @brief 把最新角度推送给页面里的 Three.js 模型（16ms 节流，避免频繁跨进程调用）
 */
void Ywa_ThreeView::flushAngles()
{
    if (!_dirty || !_pageReady)
    {
        return;
    }
    _dirty = false;
#if defined(YWA_HAS_WEBENGINE) && YWA_HAS_WEBENGINE
    auto* webView = static_cast<QWebEngineView*>(_webView);
    if (!webView)
    {
        return;
    }
    const QString script = QStringLiteral("window.setAngles(%1,%2,%3)")
                               .arg(_xDeg, 0, 'f', 3)
                               .arg(_yDeg, 0, 'f', 3)
                               .arg(_zDeg, 0, 'f', 3);
    webView->page()->runJavaScript(script);
#endif
}
