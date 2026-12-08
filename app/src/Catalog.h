#pragma once
#include <QJsonObject>
#include <QList>
#include <QSqlDatabase>
#include <QStringList>
#include <QVariantMap>

struct Category {
    QString id;    // identifiant stable, sûr pour une URL
    QString name;  // nom affiché dans KiCad
    int count = 0;
};

// Catalogue de composants stocké dans SQLite (catalog.db dans le dossier Component_KC).
class Catalog {
public:
    static const QStringList columns;       // colonnes (hors id), dans l'ordre d'affichage
    static const QStringList columnLabels;  // libellés français correspondants

    bool open(const QString &path, QString *err);
    QSqlDatabase db() const { return m_db; }

    int addPart(const QVariantMap &fields);
    bool isEmpty() const;
    bool hasLcsc(const QString &lcsc) const;

    QList<Category> categories() const;
    QList<QVariantMap> partsInCategory(const QString &categoryName) const;
    QVariantMap part(int id) const;

    static QString categoryId(const QString &name);
    static QString categoryFromId(const QString &id);
    static QJsonObject partJson(const QVariantMap &p, bool full);

private:
    QSqlDatabase m_db;
};
