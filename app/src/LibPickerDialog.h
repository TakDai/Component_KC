#pragma once
#include <QDialog>

class QLineEdit;
class QListWidget;
class QLabel;

// Sélecteur "Bibliothèque:Élément" parmi les bibliothèques KiCad configurées
// (sym-lib-table / fp-lib-table globales).
class LibPickerDialog : public QDialog {
    Q_OBJECT
public:
    enum Mode { Symbols, Footprints };
    LibPickerDialog(Mode mode, const QString &kicadVersion, const QString &title, QWidget *parent = nullptr);
    QString selection() const;  // "Lib:Nom" ou vide

private:
    void loadLib();
    void applyFilter();

    Mode m_mode;
    QString m_version;
    QLineEdit *m_libFilter, *m_itemFilter;
    QListWidget *m_libs, *m_items;
    QLabel *m_status;
    QHash<QString, QString> m_paths;  // nom lib -> chemin résolu
};
