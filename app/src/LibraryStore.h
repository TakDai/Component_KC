#pragma once
#include <QString>
#include <QStringList>
#include <QVariantMap>

// Gestion des bibliothèques du dépôt Component_KC (symboles, empreintes, modèles 3D)
// et lecture des bibliothèques KiCad.
class LibraryStore {
public:
    static constexpr const char *LibName = "Component_KC";

    explicit LibraryStore(const QString &root = {}) : m_root(root) {}
    void setRoot(const QString &root) { m_root = root; }
    QString root() const { return m_root; }

    QString symbolFile() const { return m_root + "/symbols/Component_KC.kicad_sym"; }
    QString footprintDir() const { return m_root + "/footprints/Component_KC.pretty"; }
    QString modelDir() const { return m_root + "/3dmodels/Component_KC.3dshapes"; }
    QString httpLibFile() const { return m_root + "/Component_KC.kicad_httplib"; }

    bool ensureStructure(QString *err) const;

    struct ImportResult {
        QStringList symbols;     // noms des symboles ajoutés (ou déjà présents)
        QStringList footprints;  // noms des empreintes ajoutées
        int models = 0;
        QVariantMap firstSymbolProps;  // propriétés du premier symbole (Datasheet, Value...)
    };
    // Importe tous les .kicad_sym / .kicad_mod / .step / .wrl trouvés dans un dossier.
    ImportResult importDirectory(const QString &dir) const;
    static bool extractZip(const QString &zip, const QString &destDir, QString *err);

    // Lecture de bibliothèques KiCad quelconques.
    static QStringList symbolsIn(const QString &path);     // .kicad_sym ou dossier .kicad_symdir
    static QStringList footprintsIn(const QString &dir);   // dossier .pretty

private:
    QString m_root;
};
