#include "LibraryStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

static QString readText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static bool writeText(const QString &path, const QString &text)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(text.toUtf8());
    return true;
}

bool LibraryStore::ensureStructure(QString *err) const
{
    for (const QString &d : {footprintDir(), modelDir(), m_root + "/symbols", m_root + "/vendor"})
        if (!QDir().mkpath(d)) {
            if (err) *err = "Impossible de créer " + d;
            return false;
        }
    if (!QFile::exists(symbolFile()))
        writeText(symbolFile(), "(kicad_symbol_lib\n\t(version 20231120)\n\t(generator \"ComponentKC\")\n"
                                "\t(generator_version \"10.0\")\n)\n");
    return true;
}

// Blocs (symbol "NOM" ...) de premier niveau (on ignore les sous-unités NOM_x_y).
static QList<QPair<QString, QString>> topLevelSymbols(const QString &text)
{
    QList<QPair<QString, QString>> out;
    static const QRegularExpression re(R"re(\(symbol\s+"([^"]+)")re");
    static const QRegularExpression unit(".+_\\d+_\\d+$");
    int pos = 0;
    while (true) {
        auto m = re.match(text, pos);
        if (!m.hasMatch()) break;
        const int start = m.capturedStart();
        int depth = 0, end = start;
        bool inStr = false;
        for (int j = start; j < text.size(); ++j) {
            const QChar c = text[j];
            if (c == '"' && (j == 0 || text[j - 1] != '\\')) inStr = !inStr;
            if (inStr) continue;
            if (c == '(') ++depth;
            else if (c == ')' && --depth == 0) { end = j; break; }
        }
        if (!unit.match(m.captured(1)).hasMatch())
            out << qMakePair(m.captured(1), text.mid(start, end - start + 1));
        pos = end + 1;
    }
    return out;
}

static QVariantMap symbolProps(const QString &block)
{
    QVariantMap props;
    static const QRegularExpression re(R"re(\(property\s+"([^"]+)"\s+"([^"]*)")re");
    auto it = re.globalMatch(block);
    while (it.hasNext()) {
        auto m = it.next();
        props[m.captured(1)] = m.captured(2);
    }
    return props;
}

LibraryStore::ImportResult LibraryStore::importDirectory(const QString &dir) const
{
    ImportResult res;
    ensureStructure(nullptr);
    QString lib = readText(symbolFile());
    bool libChanged = false;

    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo fi(path);
        const QString ext = fi.suffix().toLower();

        if (ext == "kicad_mod") {
            QString t = readText(path);
            // (model "chemin/avec espaces/X.wrl" ...) ou (model chemin/X.wrl ...)
            static const QRegularExpression model(R"re(\(model\s+(?:"([^"]*)"|([^\s)]+)))re");
            QString out;
            int last = 0;
            auto mit = model.globalMatch(t);
            while (mit.hasNext()) {
                const auto m = mit.next();
                QString src = m.captured(1).isNull() ? m.captured(2) : m.captured(1);
                src.replace('\\', '/');
                out += t.mid(last, m.capturedStart() - last) + "(model \"${COMPONENT_KC_DIR}/3dmodels/Component_KC.3dshapes/"
                       + src.section('/', -1) + "\"";
                last = m.capturedEnd();
            }
            t = out + t.mid(last);
            writeText(footprintDir() + "/" + fi.fileName(), t);
            res.footprints << fi.completeBaseName();
        } else if (ext == "step" || ext == "stp" || ext == "wrl") {
            const QString dst = modelDir() + "/" + fi.fileName();
            QFile::remove(dst);
            if (QFile::copy(path, dst)) ++res.models;
        } else if (ext == "kicad_sym") {
            for (auto [name, block] : topLevelSymbols(readText(path))) {
                if (res.firstSymbolProps.isEmpty()) res.firstSymbolProps = symbolProps(block);
                res.symbols << name;
                if (lib.contains("(symbol \"" + name + "\"")) continue;
                static const QRegularExpression fp(R"re((\(property\s+"Footprint"\s+")[^":]*:)re");
                block.replace(fp, "\\1Component_KC:");
                const int end = lib.lastIndexOf(')');
                QString head = lib.left(end);
                while (head.endsWith('\n')) head.chop(1);
                lib = head + "\n\t" + block + "\n)\n";
                libChanged = true;
            }
        }
    }
    if (libChanged) writeText(symbolFile(), lib);
    return res;
}

bool LibraryStore::extractZip(const QString &zip, const QString &destDir, QString *err)
{
    QDir().mkpath(destDir);
    QProcess p;
#if defined(Q_OS_LINUX)
    p.start("unzip", {"-o", "-q", zip, "-d", destDir});
#else
    p.start("tar", {"-xf", zip, "-C", destDir});  // bsdtar : fourni par Windows 10+ et macOS
#endif
    if (!p.waitForFinished(120000) || p.exitCode() != 0) {
        if (err) *err = "Extraction impossible : " + QString::fromLocal8Bit(p.readAllStandardError()) + p.errorString();
        return false;
    }
    return true;
}

QStringList LibraryStore::symbolsIn(const QString &path)
{
    QStringList out;
    if (QFileInfo(path).isDir()) {  // format "kicad_symdir" : un fichier par symbole
        for (const QFileInfo &fi : QDir(path).entryInfoList({"*.kicad_sym"}, QDir::Files))
            out << fi.completeBaseName();
    } else {
        for (const auto &s : topLevelSymbols(readText(path))) out << s.first;
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

QStringList LibraryStore::footprintsIn(const QString &dir)
{
    QStringList out;
    for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.kicad_mod"}, QDir::Files))
        out << fi.completeBaseName();
    out.sort(Qt::CaseInsensitive);
    return out;
}
