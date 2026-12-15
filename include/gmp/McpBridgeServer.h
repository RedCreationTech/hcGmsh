#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>

#include <functional>

namespace gmp {

// gmp_ise 内置的轻量级本机回环 HTTP/JSON-RPC 桥（默认 127.0.0.1:18420）。
// 供独立 gmp_mcp 进程在客户现场演示时实时驱动 3D 视口、项目载入与抓图，
// 零 Qt Widgets 依赖，可在无头环境与 CTest 中独立验证。
class McpBridgeServer : public QObject {
  Q_OBJECT
 public:
  using RpcHandler = std::function<QJsonObject(const QString& method,
                                               const QJsonObject& params)>;

  explicit McpBridgeServer(QObject* parent = nullptr);

  void set_handler(RpcHandler handler) { handler_ = std::move(handler); }
  void set_auth_token(const QString& token) { auth_token_ = token.trimmed(); }

  bool start(quint16 port = 18420, QString* error = nullptr);
  void stop();
  bool is_listening() const;
  quint16 port() const;

 private:
  void on_new_connection();
  void process_request(QTcpSocket* socket);

  QTcpServer* server_ = nullptr;
  RpcHandler handler_;
  QString auth_token_;
};

}  // namespace gmp
