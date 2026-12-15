#include "gmp/McpBridgeServer.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QTcpSocket>

namespace gmp {

namespace {

void send_json(QTcpSocket* socket, int status, const QByteArray& reason,
               const QJsonObject& obj) {
  const QByteArray body = QJsonDocument(obj).toJson(QJsonDocument::Compact);
  QByteArray resp;
  resp += "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
  resp += "Content-Type: application/json\r\n";
  resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
  resp += "Connection: close\r\n\r\n";
  resp += body;
  socket->write(resp);
  socket->flush();
  socket->disconnectFromHost();
}

}  // namespace

McpBridgeServer::McpBridgeServer(QObject* parent) : QObject(parent) {}

bool McpBridgeServer::start(quint16 port, QString* error) {
  if (!server_) {
    server_ = new QTcpServer(this);
    connect(server_, &QTcpServer::newConnection, this,
            &McpBridgeServer::on_new_connection);
  }
  if (server_->isListening()) {
    server_->close();
  }
  // 强制仅绑定本机回环地址，防止外部网络未经 MCP 网关直接控制桌面 GUI。
  if (!server_->listen(QHostAddress::LocalHost, port)) {
    if (error) *error = server_->errorString();
    return false;
  }
  return true;
}

void McpBridgeServer::stop() {
  if (server_ && server_->isListening()) {
    server_->close();
  }
}

bool McpBridgeServer::is_listening() const {
  return server_ && server_->isListening();
}

quint16 McpBridgeServer::port() const {
  return server_ ? server_->serverPort() : 0;
}

void McpBridgeServer::on_new_connection() {
  while (server_->hasPendingConnections()) {
    QTcpSocket* socket = server_->nextPendingConnection();
    auto* buf = new QByteArray();
    connect(socket, &QTcpSocket::disconnected, socket, [socket, buf]() {
      delete buf;
      socket->deleteLater();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket, buf]() {
      buf->append(socket->readAll());
      const int header_end = buf->indexOf("\r\n\r\n");
      if (header_end < 0) return;
      int content_length = 0;
      for (const QByteArray& line : buf->left(header_end).split('\n')) {
        const QByteArray t = line.trimmed();
        if (t.toLower().startsWith("content-length:")) {
          content_length = t.mid(15).trimmed().toInt();
        }
      }
      if (buf->size() < header_end + 4 + content_length) return;
      socket->setProperty("_bridge_raw", *buf);
      process_request(socket);
    });
  }
}

void McpBridgeServer::process_request(QTcpSocket* socket) {
  const QByteArray raw = socket->property("_bridge_raw").toByteArray();
  const int header_end = raw.indexOf("\r\n\r\n");
  const QList<QByteArray> header_lines = raw.left(header_end).split('\n');
  const QByteArray body = raw.mid(header_end + 4);

  if (header_lines.isEmpty()) {
    send_json(socket, 400, "Bad Request",
              QJsonObject{{"ok", false}, {"error", "Empty request"}});
    return;
  }

  const QList<QByteArray> req_parts = header_lines.first().trimmed().split(' ');
  const QByteArray method = req_parts.value(0);
  const QByteArray path = req_parts.value(1);

  if (!auth_token_.isEmpty()) {
    QByteArray auth_hdr;
    for (int i = 1; i < header_lines.size(); ++i) {
      const QByteArray line = header_lines[i].trimmed();
      if (line.toLower().startsWith("authorization:")) {
        auth_hdr = line.mid(14).trimmed();
        break;
      }
    }
    if (auth_hdr != ("Bearer " + auth_token_).toUtf8()) {
      send_json(socket, 401, "Unauthorized",
                QJsonObject{{"ok", false}, {"error", "Unauthorized"}});
      return;
    }
  }

  if (method == "GET" && path == "/health") {
    send_json(socket, 200, "OK",
              QJsonObject{{"ok", true},
                          {"service", "gmp_ise_mcp_bridge"},
                          {"port", static_cast<int>(port())}});
    return;
  }

  if (method == "POST" && path == "/rpc") {
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
      send_json(socket, 400, "Bad Request",
                QJsonObject{{"ok", false}, {"error", perr.errorString()}});
      return;
    }
    if (!handler_) {
      send_json(socket, 503, "Service Unavailable",
                QJsonObject{{"ok", false}, {"error", "No RPC handler bound"}});
      return;
    }
    const QJsonObject req = doc.object();
    const QJsonObject result =
        handler_(req.value("method").toString(), req.value("params").toObject());
    send_json(socket, 200, "OK", result);
    return;
  }

  send_json(socket, 404, "Not Found",
            QJsonObject{{"ok", false}, {"error", "Unknown endpoint"}});
}

}  // namespace gmp
