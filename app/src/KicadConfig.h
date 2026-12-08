#pragma once
#include <QList>
#include <QString>
#include <QStringList>

// Accès à la configuration utilisateur de KiCad (tables de bibliothèques, variables).
namespace KicadConfig {

struct LibEntry {
    QString name, type, uri;
};

QString configBase();                        // ex. %APPDATA%/kicad
QStringList installedVersions();             // ex. {"9.0", "10.0"}
QString defaultVersion();                    // dernière version détectée, sinon "10.0"
QString configDir(const QString &version);   // configBase()/version

QList<LibEntry> readLibTable(const QString &path);
bool upsertLib(const QString &tablePath, const QString &tableKind, const LibEntry &e,
               const QString &descr, QString *err);
bool removeLib(const QString &tablePath, const QString &name);

QString envVar(const QString &version, const QString &name);
bool setEnvVar(const QString &version, const QString &name, const QString &value, QString *err);

// Remplace ${VAR} par sa valeur (kicad_common.json, environnement, chemins d'installation).
QString resolve(const QString &uri, const QString &version);

}  // namespace KicadConfig
