#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

#include <iostream>
#include <string>

#include "gmp/Env.h"
#include "gmp/McpServer.h"

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("gmp_mcp"));
  app.setApplicationVersion(QStringLiteral("1.0.0"));

  gmp::load_dotenv();

  QCommandLineParser parser;
  parser.setApplicationDescription(
      QStringLiteral("GMP-ISE (hcGmsh) Virtual Specimen Simulation MCP Server"));
  parser.addHelpOption();
  parser.addVersionOption();

  QCommandLineOption stdio_opt(
      QStringLiteral("stdio"),
      QStringLiteral("Run MCP over stdin/stdout (default transport)."));
  QCommandLineOption http_opt(
      QStringLiteral("http"),
      QStringLiteral("Run MCP Streamable HTTP on host:port (e.g. 127.0.0.1:18430)."),
      QStringLiteral("bind"));
  QCommandLineOption workspace_opt(
      QStringLiteral("workspace"),
      QStringLiteral("Default workspace directory for generated specimen projects."),
      QStringLiteral("dir"));
  QCommandLineOption gui_bridge_opt(
      QStringLiteral("gui-bridge"),
      QStringLiteral("Live gmp_ise GUI bridge URL (default http://127.0.0.1:18420)."),
      QStringLiteral("url"));
  QCommandLineOption headless_opt(
      QStringLiteral("headless"),
      QStringLiteral("Disable Live GUI bridge forwarding (pure headless mode)."));
  QCommandLineOption lims_opt(
      QStringLiteral("lims-url"),
      QStringLiteral("Override LIMS Facade base URL."), QStringLiteral("url"));

  parser.addOption(stdio_opt);
  parser.addOption(http_opt);
  parser.addOption(workspace_opt);
  parser.addOption(gui_bridge_opt);
  parser.addOption(headless_opt);
  parser.addOption(lims_opt);
  parser.process(app);

  gmp::McpServerConfig cfg;
  cfg.default_workspace = parser.value(workspace_opt);
  if (cfg.default_workspace.isEmpty()) {
    cfg.default_workspace =
        QString::fromLocal8Bit(qgetenv("GMP_MCP_WORKSPACE")).trimmed();
  }
  cfg.lims_base_url = parser.value(lims_opt);
  cfg.http_auth_token =
      QString::fromLocal8Bit(qgetenv("GMP_MCP_TOKEN")).trimmed();
  cfg.gui_bridge_token =
      QString::fromLocal8Bit(qgetenv("GMP_MCP_BRIDGE_TOKEN")).trimmed();

  if (!parser.isSet(headless_opt)) {
    cfg.gui_bridge_url = parser.value(gui_bridge_opt);
    if (cfg.gui_bridge_url.isEmpty()) {
      cfg.gui_bridge_url =
          QString::fromLocal8Bit(qgetenv("GMP_MCP_GUI_BRIDGE_URL")).trimmed();
    }
    if (cfg.gui_bridge_url.isEmpty()) {
      cfg.gui_bridge_url = QStringLiteral("http://127.0.0.1:18420");
    }
  }

  gmp::McpServer server(cfg);

  if (parser.isSet(http_opt)) {
    const QString bind = parser.value(http_opt).trimmed();
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 18430;
    const int colon = bind.lastIndexOf(':');
    if (colon > 0) {
      host = bind.left(colon);
      port = static_cast<quint16>(bind.mid(colon + 1).toUInt());
    } else if (!bind.isEmpty()) {
      port = static_cast<quint16>(bind.toUInt());
    }
    QString err;
    if (!server.start_http(host, port, &err)) {
      std::cerr << "[gmp_mcp] Failed to listen on " << host.toStdString() << ":"
                << port << " - " << err.toStdString() << std::endl;
      return 1;
    }
    std::cerr << "[gmp_mcp] Streamable HTTP MCP listening on http://"
              << host.toStdString() << ":" << server.http_port() << "/mcp"
              << std::endl;
    return app.exec();
  }

  // 默认 stdio 传输：stdout 仅输出标准 JSON-RPC，所有日志写 stderr。
  std::cerr << "[gmp_mcp] stdio MCP server ready (workspace="
            << cfg.default_workspace.toStdString() << ", gui_bridge="
            << (cfg.gui_bridge_url.isEmpty() ? "disabled"
                                             : cfg.gui_bridge_url.toStdString())
            << ")" << std::endl;

  std::string line;
  while (std::getline(std::cin, line)) {
    // 兼容可选 Content-Length 头帧格式与标准行分隔 JSON-RPC
    if (line.rfind("Content-Length:", 0) == 0 ||
        line.rfind("content-length:", 0) == 0) {
      const int len = std::stoi(line.substr(15));
      while (std::getline(std::cin, line) && !line.empty() && line != "\r") {
      }
      std::string payload(static_cast<std::size_t>(len), '\0');
      std::cin.read(payload.data(), len);
      line = payload;
    }
    const QByteArray raw = QByteArray::fromStdString(line).trimmed();
    if (raw.isEmpty()) continue;

    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
      QJsonObject err_resp{
          {"jsonrpc", "2.0"},
          {"id", QJsonValue()},
          {"error",
           QJsonObject{{"code", -32700},
                       {"message",
                        QStringLiteral("Parse error: %1").arg(perr.errorString())}}},
      };
      std::cout << QJsonDocument(err_resp)
                       .toJson(QJsonDocument::Compact)
                       .toStdString()
                << std::endl;
      continue;
    }
    bool has_resp = false;
    const QJsonObject resp = server.handle_request(doc.object(), &has_resp);
    if (has_resp) {
      std::cout << QJsonDocument(resp)
                       .toJson(QJsonDocument::Compact)
                       .toStdString()
                << std::endl;
    }
  }
  return 0;
}
