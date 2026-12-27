#include <QApplication>
#include <QDebug>
#include <QString>
#include <QTimer>

#ifdef GMP_ENABLE_VTK_VIEWER
#include <QSurfaceFormat>
#include <QVTKOpenGLNativeWidget.h>
#endif

#ifdef GMP_ENABLE_GMSH_GUI
#include "PinnedEdgeMesher.h"
#include "gmp/OccBridge.h"
#endif

#include "gmp/MainWindow.h"
#include "gmp/Env.h"
#include "gmp/ComboPopupFix.h"
#include "gmp/OperationLog.h"
#include "gmp/VtkOutputLog.h"
#include "gmp/AppStyle.h"
#include "gmp/IconFactory.h"
#include "gmp/MacWindowZoomFix.h"
#include "gmp/MacCursorImageFix.h"

int main(int argc, char** argv) {
#ifdef GMP_ENABLE_GMSH_GUI
  if (argc == 3 && QByteArray(argv[1]) == "--mesh-pinned-edges") {
    QCoreApplication worker(argc, argv);
    return gmp::edge_worker::run(worker.arguments().at(2));
  }
#endif
#ifdef GMP_ENABLE_VTK_VIEWER
  QSurfaceFormat::setDefaultFormat(QVTKOpenGLNativeWidget::defaultFormat());
#endif
  QApplication app(argc, argv);

  // macOS：标题栏真实双击在 AppKit 层被 NSWindow 消费（Qt eventFilter
  // 收不到），原生 zoom 对手册工作窗异常；swizzle -zoom: 分流到 Qt
  // toggle。须在 QApplication 构造后、任何 NSWindow 创建前装一次。
  gmp::install_mac_window_zoom_fix();

  // macOS：Qt 6.11.1 + macOS 26 下 Qt 内部位图光标（WaitCursor 等）经
  // QImage::toCGImage 转 NSImage 时 colorspace 野指针崩溃；在
  // +imageFromQImage: 入口换安全实现。须在 QApplication 构造后装一次。
  gmp::install_mac_cursor_image_fix();

  // 全局统一样式须设在 QApplication 级：主窗口样式表不覆盖独立顶级
  // 工作窗/浮动表单（Sketch/Mesh/Job/表单均为无父对象工具窗），
  // 且控件带局部样式表时其 tooltip 只继承应用级规则。
  app.setStyleSheet(gmp::app_style_sheet());

  // 全局下拉框滚轮拦截：选项只能通过展开下拉点选切换。
  gmp::install_combo_wheel_block(&app);

  // 操作日志必须先于一切业务初始化，保证启动期错误也留痕。
  gmp::init_operation_log();
  gmp::log_operation(
      "app", QString("GMP-ISE starting (pid %1)").arg(app.applicationPid()));

  // VTK 消息同时写 <exe_dir>/logs/vtk-output.log 并保留原生输出窗口
  // （Windows 上警告仍弹窗，便于现场发现；日志供事后排查）。
  gmp::init_vtk_output_log();

  const QString env_path = gmp::load_dotenv();
  if (!env_path.isEmpty()) {
    qInfo() << "Loaded local environment configuration:" << env_path;
    gmp::log_operation("app", "Loaded local environment configuration: " +
                                  env_path);
  }

#ifdef GMP_ENABLE_GMSH_GUI
  // WS0-A 冒烟测试: GMP_WS0_SMOKE=1 时在 GUI 启动前运行, 不影响正常启动
  if (qgetenv("GMP_WS0_SMOKE") == "1") {
    qInfo() << "[WS0] occ_direct_call_smoke:" << gmp::occ_direct_call_smoke();
    qInfo() << "[WS0] planegcs_smoke:" << gmp::planegcs_smoke();
  }
#endif

  gmp::MainWindow window;

  // 图标体系初始化（QtAwesome / FA7 Free，须在 QApplication 之后、UI 构造前）
  gmp::icons::init(&window);
  // 开发工具：GMP_ICON_AUDIT=1 时报告映射表中渲染为空白的字形。
  if (qEnvironmentVariableIsSet("GMP_ICON_AUDIT")) {
    const QStringList blank = gmp::icons::auditBlankGlyphs();
    qWarning("[icon-audit] total mapped glyphs checked, blank: %d",
             int(blank.size()));
    for (const QString& glyph : blank) {
      qWarning("[icon-audit] blank glyph: %s", qPrintable(glyph));
    }
  }
  window.show();

  // MCP Live GUI Bridge：支持 --mcp-bridge[=port] 或 GMP_MCP_BRIDGE_PORT 启动
  quint16 mcp_bridge_port = 0;
  for (int i = 1; i < argc; ++i) {
    const QString arg = QString::fromLocal8Bit(argv[i]);
    if (arg == QLatin1String("--mcp-bridge")) {
      mcp_bridge_port = 18420;
    } else if (arg.startsWith(QLatin1String("--mcp-bridge="))) {
      bool ok = false;
      const uint p = arg.mid(13).toUInt(&ok);
      if (ok && p > 0 && p <= 65535) mcp_bridge_port = static_cast<quint16>(p);
    }
  }
  if (mcp_bridge_port == 0 && qEnvironmentVariableIsSet("GMP_MCP_BRIDGE_PORT")) {
    bool ok = false;
    const uint p = QString::fromLocal8Bit(qgetenv("GMP_MCP_BRIDGE_PORT"))
                       .trimmed()
                       .toUInt(&ok);
    if (ok && p > 0 && p <= 65535) mcp_bridge_port = static_cast<quint16>(p);
  }
  if (mcp_bridge_port > 0) {
    QString err;
    if (!window.start_mcp_bridge(mcp_bridge_port, &err)) {
      qWarning("[mcp] Failed to start MCP bridge on port %u: %s",
               mcp_bridge_port, qPrintable(err));
    }
  }

  // 文档截图巡览：GMP_SCREENSHOT_DIR=<目录> 时自动切换页面截图并退出
  const QByteArray shot_dir = qgetenv("GMP_SCREENSHOT_DIR");
  if (!shot_dir.isEmpty()) {
    QTimer::singleShot(1200, &window, [&window, shot_dir]() {
      window.run_screenshot_tour(QString::fromLocal8Bit(shot_dir));
    });
  }

  return app.exec();
}
