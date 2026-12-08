#pragma once
#include <QObject>
#include <QTcpServer>

class Catalog;

// Serveur REST minimal implémentant l'API "HTTP Libraries" de KiCad :
//   GET /kicad-api/v1/                      -> endpoints
//   GET /kicad-api/v1/categories.json       -> catégories
//   GET /kicad-api/v1/parts/category/X.json -> composants d'une catégorie
//   GET /kicad-api/v1/parts/N.json          -> détail d'un composant
class HttpLibServer : public QObject {
    Q_OBJECT
public:
    explicit HttpLibServer(Catalog *catalog, QObject *parent = nullptr);
    bool start(quint16 port, QString *err);
    void stop() { m_server.close(); }
    bool isListening() const { return m_server.isListening(); }
    quint16 port() const { return m_server.serverPort(); }
    QString rootUrl() const;

signals:
    void requestServed(const QString &path, int status);

private:
    void onNewConnection();
    QByteArray handle(const QString &path, int *status);

    QTcpServer m_server;
    Catalog *m_catalog;
};
