#include "MainWindow.h"
#include "KicadConfig.h"
#include "LibPickerDialog.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QSqlTableModel>
#include <QStatusBar>
#include <QTableView>
#include <QTemporaryDir>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

static constexpr const char *AllCategories = "— Tous —";
static constexpr const char *HttpLibName = "Component_KC_Catalogue";

static QString defaultPython()
{
#ifdef Q_OS_WIN
    return "python";
#else
    return "python3";
#endif
}

MainWindow::MainWindow()
{
    setWindowTitle("Component KC — catalogue de composants pour KiCad");
    resize(1300, 760);
    setAcceptDrops(true);
}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------

static bool looksLikeRepo(const QString &dir)
{
    return QFile::exists(dir + "/symbols/Component_KC.kicad_sym") || QFile::exists(dir + "/catalog.db");
}

bool MainWindow::initialize()
{
    QSettings s;
    QString root = s.value("repoDir").toString();
    if (root.isEmpty() || !QDir(root).exists()) {
        // Cherche le dépôt autour de l'exécutable puis du dossier courant.
        for (QString d : {QApplication::applicationDirPath(), QDir::currentPath()}) {
            for (int i = 0; i < 5 && root.isEmpty(); ++i) {
                if (looksLikeRepo(d)) root = d;
                d = QFileInfo(d).absolutePath();
            }
        }
    }
    if (root.isEmpty()) {
        QMessageBox::information(this, "Dossier du catalogue",
                                 "Choisissez le dossier Component_KC (clone du dépôt GitHub) ou un dossier vide "
                                 "pour créer un nouveau catalogue.");
        root = QFileDialog::getExistingDirectory(this, "Dossier Component_KC", QDir::homePath());
        if (root.isEmpty()) return false;
    }
    s.setValue("repoDir", root);
    m_store.setRoot(root);

    QString err;
    if (!m_store.ensureStructure(&err) || !m_catalog.open(root + "/catalog.db", &err)) {
        QMessageBox::critical(this, "Erreur", err);
        return false;
    }
    buildUi();
    if (m_catalog.isEmpty() && QFile::exists(root + "/bom/components.json")) seedFromBom();
    m_model->select();
    refreshCategories();

    m_server = new HttpLibServer(&m_catalog, this);
    connect(m_server, &HttpLibServer::requestServed, this, [this](const QString &path, int status) {
        statusBar()->showMessage(QString("KiCad → %1 (%2)").arg(path).arg(status), 4000);
    });
    if (!m_server->start(quint16(s.value("port", 8765).toUInt()), &err))
        QMessageBox::warning(this, "Serveur KiCad", "Impossible de démarrer le serveur : " + err
                                                         + "\nChangez le port dans Paramètres.");
    updateStatus();
    return true;
}

void MainWindow::buildUi()
{
    m_model = new QSqlTableModel(this, m_catalog.db());
    m_model->setTable("parts");
    m_model->setEditStrategy(QSqlTableModel::OnFieldChange);
    for (int i = 0; i < Catalog::columns.size(); ++i)
        m_model->setHeaderData(m_model->fieldIndex(Catalog::columns[i]), Qt::Horizontal, Catalog::columnLabels[i]);
    connect(m_model, &QSqlTableModel::dataChanged, this, [this]() { refreshCategories(); });

    m_table = new QTableView;
    m_table->setModel(m_model);
    m_table->hideColumn(m_model->fieldIndex("id"));
    m_table->setSortingEnabled(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setAlternatingRowColors(true);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setDefaultSectionSize(22);
    for (const char *c : {"name", "symbol", "footprint", "description"})
        m_table->setColumnWidth(m_model->fieldIndex(c), 200);

    m_categories = new QListWidget;
    connect(m_categories, &QListWidget::currentTextChanged, this, &MainWindow::applyFilter);
    m_search = new QLineEdit;
    m_search->setPlaceholderText("Rechercher (nom, valeur, réf. fabricant, Digi-Key, LCSC…)");
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &MainWindow::applyFilter);

    auto *right = new QWidget;
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addWidget(m_search);
    rl->addWidget(m_table);
    auto *split = new QSplitter;
    split->addWidget(m_categories);
    split->addWidget(right);
    split->setStretchFactor(1, 5);
    split->setSizes({220, 1080});
    setCentralWidget(split);

    // Barre d'outils
    auto *tb = addToolBar("Actions");
    tb->setToolButtonStyle(Qt::ToolButtonTextOnly);
    tb->addAction("Ajouter depuis LCSC…", this, &MainWindow::addFromLcsc);
    tb->addAction("Importer zip…", this, [this]() {
        importZips(QFileDialog::getOpenFileNames(this, "Archives SnapMagic / Ultra Librarian / SamacSys",
                                                 m_store.root() + "/vendor", "Archives (*.zip)"));
    });
    tb->addAction("Ajouter depuis KiCad…", this, &MainWindow::addFromKicad);
    tb->addAction("Nouveau", this, &MainWindow::addEmpty);
    tb->addAction("Supprimer", this, &MainWindow::deleteSelected);
    tb->addSeparator();
    tb->addAction("Choisir symbole…", this, &MainWindow::pickSymbol);
    tb->addAction("Choisir empreinte…", this, &MainWindow::pickFootprint);
    tb->addAction("Datasheet", this, &MainWindow::openDatasheet);
    tb->addSeparator();
    tb->addAction("Connecter à KiCad", this, &MainWindow::installInKicad);

    auto *settings = menuBar()->addMenu("Paramètres");
    settings->addAction("Dossier du catalogue…", this, &MainWindow::changeRepoDir);
    settings->addAction("Port du serveur KiCad…", this, &MainWindow::changePort);
    settings->addAction("Commande Python (easyeda2kicad)…", this, &MainWindow::changePython);
    settings->addAction("Version de KiCad…", this, &MainWindow::changeKicadVersion);
    settings->addSeparator();
    settings->addAction("Réimporter bom/bom.csv", this, &MainWindow::seedFromBom);
    settings->addAction("Ouvrir le dossier du catalogue", this,
                        [this]() { QDesktopServices::openUrl(QUrl::fromLocalFile(m_store.root())); });

    m_serverLabel = new QLabel;
    statusBar()->addPermanentWidget(m_serverLabel);
}

// ---------------------------------------------------------------------------
// Affichage
// ---------------------------------------------------------------------------

void MainWindow::refreshCategories()
{
    const QString current = m_categories->currentItem() ? m_categories->currentItem()->text() : AllCategories;
    QStringList cats;
    QSqlQuery q("SELECT DISTINCT COALESCE(NULLIF(category,''),'Divers') FROM parts ORDER BY 1", m_catalog.db());
    while (q.next()) cats << q.value(0).toString();
    QSignalBlocker b(m_categories);
    m_categories->clear();
    m_categories->addItem(AllCategories);
    m_categories->addItems(cats);
    const auto found = m_categories->findItems(current, Qt::MatchExactly);
    m_categories->setCurrentItem(found.isEmpty() ? m_categories->item(0) : found.first());
}

void MainWindow::applyFilter()
{
    QStringList conds;
    const QString cat = m_categories->currentItem() ? m_categories->currentItem()->text() : AllCategories;
    auto quote = [](QString v) { return "'" + v.replace("'", "''") + "'"; };
    if (cat != AllCategories) conds << "COALESCE(NULLIF(category,''),'Divers') = " + quote(cat);
    const QString t = m_search->text().trimmed();
    if (!t.isEmpty()) {
        QStringList ors;
        for (const char *c : {"name", "value", "mpn", "manufacturer", "digikey", "mouser", "lcsc", "description", "keywords"})
            ors << QString("%1 LIKE %2").arg(c, quote("%" + t + "%"));
        conds << "(" + ors.join(" OR ") + ")";
    }
    m_model->setFilter(conds.join(" AND "));
    m_model->select();
}

void MainWindow::updateStatus()
{
    const bool ok = m_server && m_server->isListening();
    m_serverLabel->setText(ok ? "Serveur KiCad actif : " + m_server->rootUrl() : "Serveur KiCad arrêté");
    m_serverLabel->setStyleSheet(ok ? "color: green" : "color: red");
}

int MainWindow::currentPartRow() const
{
    const QModelIndex i = m_table->currentIndex();
    return i.isValid() ? i.row() : -1;
}

// ---------------------------------------------------------------------------
// Ajout de composants
// ---------------------------------------------------------------------------

QString MainWindow::guessCategory(const QString &symbol, const QString &name)
{
    const QString s = symbol + " " + name;
    static const QList<QPair<QString, QString>> rules = {
        {"Potentiometer|POT|PDB181|PTA", "Potentiomètres"}, {"LED", "LED"},
        {"Device:R\\b|:R_|RES|^R\\d", "Résistances"}, {"Device:C\\b|:C_|CAP", "Condensateurs"},
        {"Diode|1N4|BAT|SOD", "Diodes"}, {"Transistor|BC5|2N|MOSFET", "Transistors"},
        {"Timer|555|Amplifier|OPA|LM3|TL0|MCU|DIP-|SOIC|SOP", "Circuits intégrés"},
        {"Connector|Jack|Conn_|Header|USB", "Connecteurs"}, {"Switch|SW_|Button", "Interrupteurs"}};
    for (const auto &r : rules)
        if (QRegularExpression(r.first, QRegularExpression::CaseInsensitiveOption).match(s).hasMatch()) return r.second;
    return "Divers";
}

QString MainWindow::guessReference(const QString &category)
{
    static const QHash<QString, QString> refs = {
        {"Résistances", "R"}, {"Potentiomètres", "RV"}, {"Condensateurs", "C"}, {"Diodes", "D"},
        {"LED", "D"}, {"Transistors", "Q"}, {"Connecteurs", "J"}, {"Interrupteurs", "SW"}};
    return refs.value(category, "U");
}

int MainWindow::addPartFromImport(const LibraryStore::ImportResult &r, QVariantMap f)
{
    const QVariantMap &p = r.firstSymbolProps;
    const QString sym = r.symbols.value(0);
    const QString fp = r.footprints.value(0);
    if (!f.contains("name")) f["name"] = sym.isEmpty() ? fp : sym;
    if (!sym.isEmpty()) f["symbol"] = QString("Component_KC:") + sym;
    if (!fp.isEmpty()) f["footprint"] = QString("Component_KC:") + fp;
    if (!f.contains("value")) f["value"] = p.value("Value", f["name"]);
    if (!f.contains("datasheet")) f["datasheet"] = p.value("Datasheet");
    if (!f.contains("manufacturer")) f["manufacturer"] = p.value("Manufacturer");
    if (!f.contains("description")) f["description"] = p.value("Description");
    if (!f.contains("category")) f["category"] = guessCategory(f["symbol"].toString(), f["name"].toString() + " " + fp);
    if (!f.contains("reference")) {
        QString ref = p.value("Reference").toString().remove(QRegularExpression("[?\\d]+$"));
        f["reference"] = ref.isEmpty() ? guessReference(f["category"].toString()) : ref;
    }
    return m_catalog.addPart(f);
}

void MainWindow::addFromLcsc()
{
    bool ok = false;
    const QString text = QInputDialog::getText(this, "Ajouter depuis LCSC",
        "Numéro(s) LCSC séparés par des espaces (ex. C46749 C2286).\n"
        "Trouvez-les sur jlcpcb.com/parts ou lcsc.com :", QLineEdit::Normal, {}, &ok);
    if (!ok) return;
    const QStringList ids = text.toUpper().split(QRegularExpression("[\\s,;]+"), Qt::SkipEmptyParts);
    for (const QString &id : ids) {
        if (!QRegularExpression("^C\\d+$").match(id).hasMatch()) {
            QMessageBox::warning(this, "LCSC", id + " n'est pas un numéro LCSC valide (format C123456).");
            return;
        }
        if (m_catalog.hasLcsc(id) &&
            QMessageBox::question(this, "LCSC", id + " est déjà dans le catalogue. L'ajouter quand même ?") != QMessageBox::Yes)
            continue;
        m_lcscQueue << id;
    }
    if (!m_proc) runNextLcsc();
}

void MainWindow::runNextLcsc()
{
    if (m_lcscQueue.isEmpty()) {
        statusBar()->showMessage("Import LCSC terminé.", 5000);
        return;
    }
    const QString id = m_lcscQueue.takeFirst();
    auto *tmp = new QTemporaryDir;
    m_procDir = tmp->path();
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    statusBar()->showMessage("Téléchargement de " + id + " via easyeda2kicad…");
    QApplication::setOverrideCursor(Qt::BusyCursor);

    connect(m_proc, &QProcess::finished, this, [this, id, tmp](int code, QProcess::ExitStatus) {
        QApplication::restoreOverrideCursor();
        const QString log = QString::fromLocal8Bit(m_proc->readAll());
        m_proc->deleteLater();
        m_proc = nullptr;
        const auto r = m_store.importDirectory(m_procDir);
        delete tmp;
        if (code != 0 || (r.symbols.isEmpty() && r.footprints.isEmpty())) {
            QMessageBox::warning(this, "LCSC " + id, "Échec du téléchargement.\n\n" + log.right(1500));
        } else {
            QVariantMap f{{"lcsc", id}, {"quantity", 0}};
            addPartFromImport(r, f);
            m_model->select();
            refreshCategories();
        }
        runNextLcsc();
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        QApplication::restoreOverrideCursor();
        m_lcscQueue.clear();
        QMessageBox::warning(this, "Python introuvable",
            "Impossible de lancer « " + QSettings().value("python", defaultPython()).toString()
            + " ».\nInstallez Python puis : python -m pip install easyeda2kicad\n"
              "ou réglez la commande dans Paramètres.");
        m_proc->deleteLater();
        m_proc = nullptr;
    });
    m_proc->start(QSettings().value("python", defaultPython()).toString(),
                  {"-m", "easyeda2kicad", "--full", "--lcsc_id=" + id, "--output=" + m_procDir + "/lib", "--overwrite"});
}

void MainWindow::importZips(const QStringList &zips)
{
    int added = 0;
    for (const QString &zip : zips) {
        QTemporaryDir tmp;
        QString err;
        if (!LibraryStore::extractZip(zip, tmp.path(), &err)) {
            QMessageBox::warning(this, "Import", QFileInfo(zip).fileName() + " : " + err);
            continue;
        }
        const auto r = m_store.importDirectory(tmp.path());
        if (r.symbols.isEmpty() && r.footprints.isEmpty()) {
            QMessageBox::warning(this, "Import", QFileInfo(zip).fileName()
                + " : aucun fichier KiCad trouvé (téléchargez le format « KiCad »).");
            continue;
        }
        // Garde une copie de l'archive dans vendor/
        const QString dst = m_store.root() + "/vendor/" + QFileInfo(zip).fileName();
        if (QFileInfo(zip).absoluteFilePath() != QFileInfo(dst).absoluteFilePath()) {
            QFile::remove(dst);
            QFile::copy(zip, dst);
        }
        QVariantMap f{{"quantity", 0}};
        f["mpn"] = r.symbols.value(0, r.footprints.value(0));
        if (addPartFromImport(r, f) > 0) ++added;
    }
    m_model->select();
    refreshCategories();
    if (added) statusBar()->showMessage(QString("%1 composant(s) importé(s).").arg(added), 5000);
}

void MainWindow::addFromKicad()
{
    const QString version = QSettings().value("kicadVersion", KicadConfig::defaultVersion()).toString();
    LibPickerDialog sd(LibPickerDialog::Symbols, version, "1/2 — Choisir le symbole", this);
    if (sd.exec() != QDialog::Accepted || sd.selection().isEmpty()) return;
    LibPickerDialog fd(LibPickerDialog::Footprints, version, "2/2 — Choisir l'empreinte (Annuler = aucune)", this);
    const QString fp = fd.exec() == QDialog::Accepted ? fd.selection() : QString();

    const QString sym = sd.selection();
    const QString name = sym.section(':', 1);
    QVariantMap f{{"name", name}, {"value", name}, {"symbol", sym}, {"footprint", fp}, {"quantity", 0}};
    f["category"] = guessCategory(sym, name);
    f["reference"] = guessReference(f["category"].toString());
    m_catalog.addPart(f);
    m_model->select();
    refreshCategories();
}

void MainWindow::addEmpty()
{
    QVariantMap f{{"name", "Nouveau composant"}, {"category", "Divers"}, {"quantity", 0}};
    m_catalog.addPart(f);
    m_model->select();
    refreshCategories();
}

void MainWindow::deleteSelected()
{
    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    if (QMessageBox::question(this, "Supprimer", QString("Supprimer %1 composant(s) du catalogue ?\n"
                              "(les fichiers de bibliothèque sont conservés)").arg(rows.size())) != QMessageBox::Yes)
        return;
    QList<int> r;
    for (const auto &i : rows) r << i.row();
    std::sort(r.rbegin(), r.rend());
    for (int row : r) m_model->removeRow(row);
    m_model->select();
    refreshCategories();
}

void MainWindow::pickSymbol()
{
    const int row = currentPartRow();
    if (row < 0) return;
    LibPickerDialog d(LibPickerDialog::Symbols, QSettings().value("kicadVersion", KicadConfig::defaultVersion()).toString(),
                      "Choisir le symbole", this);
    if (d.exec() == QDialog::Accepted && !d.selection().isEmpty())
        m_model->setData(m_model->index(row, m_model->fieldIndex("symbol")), d.selection());
}

void MainWindow::pickFootprint()
{
    const int row = currentPartRow();
    if (row < 0) return;
    LibPickerDialog d(LibPickerDialog::Footprints, QSettings().value("kicadVersion", KicadConfig::defaultVersion()).toString(),
                      "Choisir l'empreinte", this);
    if (d.exec() == QDialog::Accepted && !d.selection().isEmpty())
        m_model->setData(m_model->index(row, m_model->fieldIndex("footprint")), d.selection());
}

void MainWindow::openDatasheet()
{
    const int row = currentPartRow();
    if (row < 0) return;
    QString url = m_model->data(m_model->index(row, m_model->fieldIndex("datasheet"))).toString();
    if (url.isEmpty() || url == "~") {
        const QString mpn = m_model->data(m_model->index(row, m_model->fieldIndex("mpn"))).toString();
        const QString name = m_model->data(m_model->index(row, m_model->fieldIndex("name"))).toString();
        url = "https://www.digikey.com/en/products/result?keywords=" + QUrl::toPercentEncoding(mpn.isEmpty() ? name : mpn);
    }
    QDesktopServices::openUrl(QUrl::fromUserInput(url));
}

// ---------------------------------------------------------------------------
// Connexion à KiCad
// ---------------------------------------------------------------------------

void MainWindow::installInKicad()
{
    QSettings s;
    const QString version = s.value("kicadVersion", KicadConfig::defaultVersion()).toString();
    const QString dir = KicadConfig::configDir(version);
    QString err;

    // Fichier de bibliothèque HTTP pointant vers le serveur embarqué
    QJsonObject src{{"type", "REST_API"}, {"api_version", "v1"}, {"root_url", m_server->rootUrl()},
                    {"token", "component_kc"}, {"timeout_parts_seconds", 60}, {"timeout_categories_seconds", 600}};
    QJsonObject cfg{{"meta", QJsonObject{{"version", 1.0}}}, {"name", "Component_KC Catalogue"},
                    {"description", "Catalogue servi par l'application Component KC"}, {"source", src}};
    QFile f(m_store.httpLibFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::critical(this, "KiCad", "Écriture impossible : " + f.fileName());
        return;
    }
    f.write(QJsonDocument(cfg).toJson());
    f.close();

    const bool ok =
        KicadConfig::setEnvVar(version, "COMPONENT_KC_DIR", QDir::toNativeSeparators(m_store.root()), &err) &&
        KicadConfig::upsertLib(dir + "/sym-lib-table", "sym_lib_table",
                               {"Component_KC", "KiCad", "${COMPONENT_KC_DIR}/symbols/Component_KC.kicad_sym"},
                               "Symboles Component_KC", &err) &&
        KicadConfig::upsertLib(dir + "/sym-lib-table", "sym_lib_table",
                               {HttpLibName, "HTTP", "${COMPONENT_KC_DIR}/Component_KC.kicad_httplib"},
                               "Catalogue Component KC (application)", &err) &&
        KicadConfig::upsertLib(dir + "/fp-lib-table", "fp_lib_table",
                               {"Component_KC", "KiCad", "${COMPONENT_KC_DIR}/footprints/Component_KC.pretty"},
                               "Empreintes Component_KC", &err);
    if (!ok) {
        QMessageBox::critical(this, "KiCad", err);
        return;
    }
    QMessageBox::information(this, "KiCad " + version,
        "Connexion configurée dans " + QDir::toNativeSeparators(dir) + ".\n\n"
        "Redémarrez KiCad. Dans l'éditeur de schéma, « Ajouter un symbole » (A) affiche maintenant :\n"
        "  • " + QString(HttpLibName) + " : votre catalogue, servi en direct par cette application\n"
        "  • Component_KC : les symboles importés\n\n"
        "Laissez cette application ouverte pendant que vous utilisez KiCad.");
}

// ---------------------------------------------------------------------------
// Paramètres
// ---------------------------------------------------------------------------

void MainWindow::changeRepoDir()
{
    const QString d = QFileDialog::getExistingDirectory(this, "Dossier Component_KC", m_store.root());
    if (d.isEmpty()) return;
    QSettings().setValue("repoDir", d);
    QMessageBox::information(this, "Dossier", "Redémarrez l'application pour utiliser le nouveau dossier.");
}

void MainWindow::changePort()
{
    bool ok = false;
    const int p = QInputDialog::getInt(this, "Port", "Port du serveur KiCad :", m_server->port() ? m_server->port() : 8765,
                                       1024, 65535, 1, &ok);
    if (!ok) return;
    QString err;
    if (!m_server->start(quint16(p), &err)) QMessageBox::warning(this, "Port", err);
    else QSettings().setValue("port", p);
    updateStatus();
    QMessageBox::information(this, "Port", "Cliquez sur « Connecter à KiCad » pour mettre à jour la configuration.");
}

void MainWindow::changePython()
{
    bool ok = false;
    const QString p = QInputDialog::getText(this, "Python", "Commande Python (avec easyeda2kicad installé) :",
                                            QLineEdit::Normal, QSettings().value("python", defaultPython()).toString(), &ok);
    if (ok && !p.isEmpty()) QSettings().setValue("python", p);
}

void MainWindow::changeKicadVersion()
{
    QStringList versions = KicadConfig::installedVersions();
    if (!versions.contains("10.0")) versions << "10.0";
    bool ok = false;
    const QString cur = QSettings().value("kicadVersion", KicadConfig::defaultVersion()).toString();
    const QString v = QInputDialog::getItem(this, "KiCad", "Version de KiCad :", versions,
                                            std::max<int>(0, versions.indexOf(cur)), true, &ok);
    if (ok && !v.isEmpty()) QSettings().setValue("kicadVersion", v);
}

// ---------------------------------------------------------------------------
// Import initial depuis bom/components.json + bom/bom.csv
// ---------------------------------------------------------------------------

static QStringList parseCsvLine(const QString &line)
{
    QStringList out;
    QString cur;
    bool q = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (q) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
            else if (c == '"') q = false;
            else cur += c;
        } else if (c == '"') q = true;
        else if (c == ',') { out << cur; cur.clear(); }
        else cur += c;
    }
    out << cur;
    return out;
}

void MainWindow::seedFromBom()
{
    const QString root = m_store.root();
    QFile jf(root + "/bom/components.json");
    QHash<QString, QJsonObject> byDigikey;
    if (jf.open(QIODevice::ReadOnly))
        for (const auto &v : QJsonDocument::fromJson(jf.readAll()).array())
            for (const auto &dk : v.toObject()["digikey"].toArray()) byDigikey[dk.toString()] = v.toObject();

    QFile cf(root + "/bom/bom.csv");
    if (!cf.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    const QStringList lines = QString::fromUtf8(cf.readAll()).split('\n', Qt::SkipEmptyParts);
    QHash<QString, int> seen;  // digikey -> id (fusion des doublons)
    int n = 0;
    for (int i = 1; i < lines.size(); ++i) {
        const QStringList c = parseCsvLine(lines[i].trimmed());
        if (c.size() < 5) continue;
        const QString dk = c[0], mpn = c[3] == "?" ? QString() : c[3], desc = c[4];
        const int qty = c[1].toInt();
        if (seen.contains(dk) && !dk.isEmpty()) {
            QSqlQuery u(m_catalog.db());
            u.prepare("UPDATE parts SET quantity = quantity + ? WHERE id = ?");
            u.addBindValue(qty);
            u.addBindValue(seen[dk]);
            u.exec();
            continue;
        }
        QVariantMap f{{"digikey", dk}, {"quantity", qty}, {"manufacturer", c[2] == "?" ? QString() : c[2]},
                      {"mpn", mpn}, {"description", desc}, {"name", mpn.isEmpty() ? dk : mpn}};
        if (c.size() > 5 && c[5].startsWith("LCSC ")) f["lcsc"] = c[5].mid(5);
        if (byDigikey.contains(dk)) {
            const QJsonObject o = byDigikey[dk];
            const QString n2 = o["name"].toString();
            f["symbol"] = "Component_KC:" + n2;
            f["footprint"] = "Component_KC:" + n2;
            f["category"] = guessCategory(o["symbol"].toString(), n2);
            f["reference"] = guessReference(f["category"].toString());
            static const QRegularExpression val("(\\d+(?:[.,]\\d+)?\\s*[kKmMuµnp]?(?:ohm|F|uF)?)\\b");
            if (auto m = val.match(desc); m.hasMatch() && f["category"].toString().contains(QRegularExpression("Résist|Potent|Conden")))
                f["value"] = m.captured(1).remove(" ohm").remove("ohm");
            if (!o["note"].toString().isEmpty()) f["notes"] = o["note"].toString();
        } else {
            f["category"] = "À identifier";
            f["notes"] = "Référence à compléter (symbole/empreinte manquants)";
        }
        const int id = m_catalog.addPart(f);
        if (!dk.isEmpty()) seen[dk] = id;
        ++n;
    }
    if (m_model) {
        m_model->select();
        refreshCategories();
    }
    statusBar()->showMessage(QString("%1 composants importés depuis bom.csv").arg(n), 5000);
}

// ---------------------------------------------------------------------------
// Événements
// ---------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls())
        if (u.toLocalFile().endsWith(".zip", Qt::CaseInsensitive)) { e->acceptProposedAction(); return; }
}

void MainWindow::dropEvent(QDropEvent *e)
{
    QStringList zips;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.toLocalFile().endsWith(".zip", Qt::CaseInsensitive)) zips << u.toLocalFile();
    importZips(zips);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_server && m_server->isListening() &&
        QMessageBox::question(this, "Quitter", "KiCad ne pourra plus lire le catalogue tant que l'application "
                                               "est fermée. Quitter ?") != QMessageBox::Yes) {
        e->ignore();
        return;
    }
    e->accept();
}
