#include "Catalog.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>

const QStringList Catalog::columns = {
    "name", "category", "value", "reference", "symbol", "footprint", "description",
    "keywords", "manufacturer", "mpn", "digikey", "mouser", "lcsc", "datasheet",
    "quantity", "notes"};

const QStringList Catalog::columnLabels = {
    "Nom", "Catégorie", "Valeur", "Réf.", "Symbole", "Empreinte", "Description",
    "Mots-clés", "Fabricant", "Réf. fabricant", "Digi-Key", "Mouser", "LCSC", "Datasheet",
    "Stock", "Notes"};

bool Catalog::open(const QString &path, QString *err)
{
    m_db = QSqlDatabase::addDatabase("QSQLITE", "catalog");
    m_db.setDatabaseName(path);
    if (!m_db.open()) {
        if (err) *err = m_db.lastError().text();
        return false;
    }
    QStringList defs;
    for (const QString &c : columns)
        defs << (c == "quantity" ? "quantity INTEGER DEFAULT 0" : c + " TEXT DEFAULT ''");
    QSqlQuery q(m_db);
    if (!q.exec("CREATE TABLE IF NOT EXISTS parts (id INTEGER PRIMARY KEY AUTOINCREMENT, "
                + defs.join(", ") + ")")) {
        if (err) *err = q.lastError().text();
        return false;
    }
    return true;
}

int Catalog::addPart(const QVariantMap &f)
{
    QStringList cols, marks;
    for (const QString &c : columns) {
        if (!f.contains(c)) continue;
        cols << c;
        marks << "?";
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO parts (" + cols.join(",") + ") VALUES (" + marks.join(",") + ")");
    for (const QString &c : cols) q.addBindValue(f.value(c));
    if (!q.exec()) return -1;
    return q.lastInsertId().toInt();
}

bool Catalog::isEmpty() const
{
    QSqlQuery q("SELECT COUNT(*) FROM parts", m_db);
    return !q.next() || q.value(0).toInt() == 0;
}

bool Catalog::hasLcsc(const QString &lcsc) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM parts WHERE lcsc = ?");
    q.addBindValue(lcsc);
    return q.exec() && q.next();
}

QString Catalog::categoryId(const QString &name)
{
    return QString::fromLatin1(name.toUtf8().toHex());
}

QString Catalog::categoryFromId(const QString &id)
{
    return QString::fromUtf8(QByteArray::fromHex(id.toLatin1()));
}

QList<Category> Catalog::categories() const
{
    QList<Category> out;
    // Seuls les composants ayant un symbole sont exposés à KiCad.
    QSqlQuery q("SELECT COALESCE(NULLIF(category,''),'Divers') AS c, COUNT(*) FROM parts "
                "WHERE symbol <> '' GROUP BY c ORDER BY c", m_db);
    while (q.next()) {
        Category c;
        c.name = q.value(0).toString();
        c.id = categoryId(c.name);
        c.count = q.value(1).toInt();
        out << c;
    }
    return out;
}

static QVariantMap recordToMap(const QSqlQuery &q)
{
    QVariantMap m;
    const QSqlRecord r = q.record();
    for (int i = 0; i < r.count(); ++i) m[r.fieldName(i)] = q.value(i);
    return m;
}

QList<QVariantMap> Catalog::partsInCategory(const QString &categoryName) const
{
    QList<QVariantMap> out;
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM parts WHERE symbol <> '' AND "
              "COALESCE(NULLIF(category,''),'Divers') = ? ORDER BY name");
    q.addBindValue(categoryName);
    if (q.exec())
        while (q.next()) out << recordToMap(q);
    return out;
}

QVariantMap Catalog::part(int id) const
{
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM parts WHERE id = ?");
    q.addBindValue(id);
    if (q.exec() && q.next()) return recordToMap(q);
    return {};
}

QJsonObject Catalog::partJson(const QVariantMap &p, bool full)
{
    auto s = [&](const char *k) { return p.value(k).toString(); };
    auto field = [](const QString &v, bool visible) {
        QJsonObject o{{"value", v}};
        if (!visible) o["visible"] = "False";
        return o;
    };
    const QString name = s("name").isEmpty() ? s("mpn") : s("name");

    QJsonObject fields;
    fields["footprint"] = field(s("footprint"), false);
    fields["datasheet"] = field(s("datasheet"), false);
    fields["value"] = field(s("value").isEmpty() ? name : s("value"), true);
    fields["reference"] = field(s("reference").isEmpty() ? "U" : s("reference"), true);
    fields["description"] = field(s("description"), false);
    fields["keywords"] = field(s("keywords"), false);
    const QList<QPair<QString, QString>> custom = {
        {"Fabricant", s("manufacturer")}, {"MPN", s("mpn")}, {"Digikey", s("digikey")},
        {"Mouser", s("mouser")}, {"LCSC", s("lcsc")}, {"Stock", s("quantity")}};
    for (const auto &c : custom)
        if (!c.second.isEmpty()) fields[c.first] = field(c.second, false);

    QJsonObject o{{"id", s("id")}, {"name", name}, {"description", s("description")},
                  {"keywords", s("keywords")}, {"fields", fields}};
    if (full) {
        o["symbolIdStr"] = s("symbol");
        o["exclude_from_bom"] = "False";
        o["exclude_from_board"] = "False";
        o["exclude_from_sim"] = "False";
    }
    return o;
}
