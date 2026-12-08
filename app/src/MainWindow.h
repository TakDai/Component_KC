#pragma once
#include "Catalog.h"
#include "HttpLibServer.h"
#include "LibraryStore.h"

#include <QMainWindow>
#include <QStringList>

class QLabel;
class QLineEdit;
class QListWidget;
class QSqlTableModel;
class QTableView;
class QProcess;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    bool initialize();  // choisit le dossier, ouvre la base, démarre le serveur

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    void buildUi();
    void refreshCategories();
    void applyFilter();
    void updateStatus();
    int currentPartRow() const;

    // Actions
    void addFromLcsc();
    void runNextLcsc();
    void importZips(const QStringList &zips);
    void addFromKicad();
    void addEmpty();
    void deleteSelected();
    void pickSymbol();
    void pickFootprint();
    void openDatasheet();
    void installInKicad();
    void changeRepoDir();
    void changePort();
    void changePython();
    void changeKicadVersion();
    void seedFromBom();

    int addPartFromImport(const LibraryStore::ImportResult &r, QVariantMap base);
    static QString guessCategory(const QString &symbol, const QString &name);
    static QString guessReference(const QString &category);

    Catalog m_catalog;
    LibraryStore m_store;
    HttpLibServer *m_server = nullptr;

    QSqlTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    QListWidget *m_categories = nullptr;
    QLineEdit *m_search = nullptr;
    QLabel *m_serverLabel = nullptr;

    QStringList m_lcscQueue;
    QVariantMap m_lcscBase;
    QProcess *m_proc = nullptr;
    QString m_procDir;
};
