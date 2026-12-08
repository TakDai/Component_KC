#include "HttpLibServer.h"
#include "Catalog.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QUrl>

HttpLibServer::HttpLibServer(Catalog *catalog, QObject *parent)
    : QObject(parent), m_catalog(catalog)
{
    connect(&m_server, &QTcpServer::newConnection, this, &HttpLibServer::onNewConnection);
}

bool HttpLibServer::start(quint16 port, QString *err)
{
    if (m_server.isListening()) m_server.close();
    if (!m_server.listen(QHostAddress::LocalHost, port)) {
        if (err) *err = m_server.errorString();
        return false;
    }
    return true;
}

QString HttpLibServer::rootUrl() const
{
    return QString("http://127.0.0.1:%1/kicad-api").arg(port());
}

void HttpLibServer::onNewConnection()
{
    while (QTcpSocket *sock = m_server.nextPendingConnection()) {
        connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
        connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
            QByteArray buf = sock->property("buf").toByteArray() + sock->readAll();
            if (!buf.contains("\r\n\r\n")) {
                if (buf.size() > 65536) sock->abort();
                else sock->setProperty("buf", buf);
                return;
            }
            const QList<QByteArray> line = buf.left(buf.indexOf("\r\n")).split(' ');
            int status = 200;
            QByteArray body;
            QString path;
            if (line.size() < 2 || (line[0] != "GET" && line[0] != "HEAD")) {
                status = 405;
                body = R"({"error":"method not allowed"})";
            } else {
                path = QUrl::fromPercentEncoding(line[1].split('?').first());
                body = handle(path, &status);
            }
            const QByteArray reason = status == 200 ? "OK" : status == 404 ? "Not Found" : "Error";
            QByteArray resp = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n"
                              "Content-Type: application/json; charset=utf-8\r\n"
                              "Content-Length: " + QByteArray::number(body.size()) + "\r\n"
                              "Connection: close\r\n\r\n";
            if (line.value(0) != "HEAD") resp += body;
            sock->write(resp);
            sock->disconnectFromHost();
            emit requestServed(path, status);
        });
    }
}

QByteArray HttpLibServer::handle(const QString &rawPath, int *status)
{
    static const QString prefix = "/kicad-api/v1/";
    QString path = rawPath;
    if (!path.endsWith('/') && path + "/" == prefix) path += '/';
    if (!path.startsWith(prefix)) {
        *status = 404;
        return R"({"error":"not found"})";
    }
    const QString rest = path.mid(prefix.size());
    auto json = [](const QJsonValue &v) {
        return v.isArray() ? QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)
                           : QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact);
    };

    if (rest.isEmpty())
        return json(QJsonObject{{"categories", ""}, {"parts", ""}});

    if (rest == "categories.json") {
        QJsonArray arr;
        for (const Category &c : m_catalog->categories())
            arr.append(QJsonObject{{"id", c.id}, {"name", c.name},
                                   {"description", QString("%1 composant(s)").arg(c.count)}});
        return json(arr);
    }

    static const QRegularExpression catRe("^parts/category/(.+)\\.json$");
    static const QRegularExpression partRe("^parts/(\\d+)\\.json$");
    if (auto m = catRe.match(rest); m.hasMatch()) {
        QJsonArray arr;
        for (const QVariantMap &p : m_catalog->partsInCategory(Catalog::categoryFromId(m.captured(1))))
            arr.append(Catalog::partJson(p, false));
        return json(arr);
    }
    if (auto m = partRe.match(rest); m.hasMatch()) {
        const QVariantMap p = m_catalog->part(m.captured(1).toInt());
        if (!p.isEmpty() && !p.value("symbol").toString().isEmpty()) return json(Catalog::partJson(p, true));
    }
    *status = 404;
    return R"({"error":"not found"})";
}
