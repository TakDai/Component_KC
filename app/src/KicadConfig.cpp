#include "KicadConfig.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVersionNumber>

namespace KicadConfig {

QString configBase()
{
#if defined(Q_OS_WIN)
    return QDir::fromNativeSeparators(qEnvironmentVariable("APPDATA")) + "/kicad";
#elif defined(Q_OS_MACOS)
    return QDir::homePath() + "/Library/Preferences/kicad";
#else
    const QString xdg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (xdg.isEmpty() ? QDir::homePath() + "/.config" : xdg) + "/kicad";
#endif
}

QStringList installedVersions()
{
    QStringList out;
    static const QRegularExpression re("^\\d+\\.\\d+$");
    for (const QString &d : QDir(configBase()).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (re.match(d).hasMatch()) out << d;
    std::sort(out.begin(), out.end(), [](const QString &a, const QString &b) {
        return QVersionNumber::fromString(a) < QVersionNumber::fromString(b);
    });
    return out;
}

QString defaultVersion()
{
    const QStringList v = installedVersions();
    return v.isEmpty() ? QStringLiteral("10.0") : v.last();
}

QString configDir(const QString &version) { return configBase() + "/" + version; }

static QString readText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

static bool writeText(const QString &path, const QString &text, QString *err)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (err) *err = f.errorString();
        return false;
    }
    f.write(text.toUtf8());
    return true;
}

QList<LibEntry> readLibTable(const QString &path)
{
    QList<LibEntry> out;
    static const QRegularExpression re(
        R"re(\(lib\s+\(name\s+"?([^")]*)"?\)\s*\(type\s+"?([^")]*)"?\)\s*\(uri\s+"?([^")]*)"?\))re");
    auto it = re.globalMatch(readText(path));
    while (it.hasNext()) {
        auto m = it.next();
        out << LibEntry{m.captured(1), m.captured(2), m.captured(3)};
    }
    return out;
}

static QString stripLib(QString text, const QString &name)
{
    const QRegularExpression re("^[ \\t]*\\(lib\\s+\\(name\\s+\"?" + QRegularExpression::escape(name)
                                    + "\"?\\).*\\R?",
                                QRegularExpression::MultilineOption);
    return text.remove(re);
}

bool upsertLib(const QString &tablePath, const QString &tableKind, const LibEntry &e,
               const QString &descr, QString *err)
{
    QFile::copy(tablePath, tablePath + ".bak");  // sauvegarde (ignorée si déjà présente)
    QString text = readText(tablePath);
    if (text.trimmed().isEmpty()) text = "(" + tableKind + "\n  (version 7)\n)\n";
    text = stripLib(text, e.name);
    const QString line = QString("  (lib (name \"%1\")(type \"%2\")(uri \"%3\")(options \"\")(descr \"%4\"))\n")
                             .arg(e.name, e.type, e.uri, descr);
    const int end = text.lastIndexOf(')');
    if (end < 0) {
        if (err) *err = "Table invalide : " + tablePath;
        return false;
    }
    QString head = text.left(end);
    while (head.endsWith('\n') || head.endsWith(' ')) head.chop(1);
    text = head + "\n" + line + ")\n";
    return writeText(tablePath, text, err);
}

bool removeLib(const QString &tablePath, const QString &name)
{
    const QString text = readText(tablePath);
    if (text.isEmpty()) return true;
    return writeText(tablePath, stripLib(text, name), nullptr);
}

static QJsonObject readCommon(const QString &version)
{
    return QJsonDocument::fromJson(readText(configDir(version) + "/kicad_common.json").toUtf8()).object();
}

QString envVar(const QString &version, const QString &name)
{
    return readCommon(version)["environment"].toObject()["vars"].toObject()[name].toString();
}

bool setEnvVar(const QString &version, const QString &name, const QString &value, QString *err)
{
    QJsonObject root = readCommon(version);
    QJsonObject env = root["environment"].toObject();
    QJsonObject vars = env["vars"].toObject();  // peut être null dans le fichier
    vars[name] = value;
    env["vars"] = vars;
    root["environment"] = env;
    return writeText(configDir(version) + "/kicad_common.json",
                     QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented)), err);
}

static QString installShare(const QString &version)
{
#if defined(Q_OS_WIN)
    return "C:/Program Files/KiCad/" + version + "/share/kicad";
#elif defined(Q_OS_MACOS)
    Q_UNUSED(version);
    return "/Applications/KiCad/KiCad.app/Contents/SharedSupport";
#else
    Q_UNUSED(version);
    for (const QString &p : {"/usr/share/kicad", "/usr/local/share/kicad"})
        if (QDir(p).exists()) return p;
    return "/usr/share/kicad";
#endif
}

QString resolve(const QString &uri, const QString &version)
{
    static const QRegularExpression re("\\$\\{([^}]+)\\}");
    static const QRegularExpression stock("^KICAD\\d*_(SYMBOL|FOOTPRINT|3DMODEL)_DIR$");
    QString out = uri;
    auto it = re.globalMatch(uri);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString var = m.captured(1);
        QString val = envVar(version, var);
        if (val.isEmpty()) val = qEnvironmentVariable(var.toUtf8().constData());
        if (val.isEmpty()) {
            if (auto s = stock.match(var); s.hasMatch()) {
                const QString kind = s.captured(1);
                val = installShare(version) + "/"
                      + (kind == "SYMBOL" ? "symbols" : kind == "FOOTPRINT" ? "footprints" : "3dmodels");
            }
        }
        out.replace(m.captured(0), val);
    }
    return QDir::fromNativeSeparators(out);
}

}  // namespace KicadConfig
