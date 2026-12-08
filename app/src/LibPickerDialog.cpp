#include "LibPickerDialog.h"
#include "KicadConfig.h"
#include "LibraryStore.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSplitter>
#include <QVBoxLayout>

LibPickerDialog::LibPickerDialog(Mode mode, const QString &version, const QString &title, QWidget *parent)
    : QDialog(parent), m_mode(mode), m_version(version)
{
    setWindowTitle(title);
    resize(820, 560);

    m_libFilter = new QLineEdit;
    m_libFilter->setPlaceholderText("Filtrer les bibliothèques…");
    m_itemFilter = new QLineEdit;
    m_itemFilter->setPlaceholderText(mode == Symbols ? "Filtrer les symboles…" : "Filtrer les empreintes…");
    m_libs = new QListWidget;
    m_items = new QListWidget;
    m_status = new QLabel;

    auto *left = new QWidget;
    auto *ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->addWidget(m_libFilter);
    ll->addWidget(m_libs);
    auto *right = new QWidget;
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addWidget(m_itemFilter);
    rl->addWidget(m_items);

    auto *split = new QSplitter;
    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(1, 2);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(split);
    lay->addWidget(m_status);
    lay->addWidget(buttons);

    const QString table = KicadConfig::configDir(version) + (mode == Symbols ? "/sym-lib-table" : "/fp-lib-table");
    for (const auto &e : KicadConfig::readLibTable(table)) {
        if (e.type.compare("KiCad", Qt::CaseInsensitive) != 0) continue;  // ignore HTTP, Legacy...
        m_paths[e.name] = KicadConfig::resolve(e.uri, version);
        m_libs->addItem(e.name);
    }
    m_libs->sortItems();
    m_status->setText(m_libs->count() ? QString("%1 bibliothèques (%2)").arg(m_libs->count()).arg(table)
                                      : "Aucune bibliothèque trouvée dans " + table);

    connect(m_libFilter, &QLineEdit::textChanged, this, [this](const QString &t) {
        for (int i = 0; i < m_libs->count(); ++i)
            m_libs->item(i)->setHidden(!m_libs->item(i)->text().contains(t, Qt::CaseInsensitive));
    });
    connect(m_libs, &QListWidget::currentTextChanged, this, &LibPickerDialog::loadLib);
    connect(m_itemFilter, &QLineEdit::textChanged, this, &LibPickerDialog::applyFilter);
    connect(m_items, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
}

void LibPickerDialog::loadLib()
{
    m_items->clear();
    const QString lib = m_libs->currentItem() ? m_libs->currentItem()->text() : QString();
    if (lib.isEmpty()) return;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString path = m_paths.value(lib);
    const QStringList names = m_mode == Symbols ? LibraryStore::symbolsIn(path) : LibraryStore::footprintsIn(path);
    QApplication::restoreOverrideCursor();
    m_items->addItems(names);
    m_status->setText(names.isEmpty() ? "Bibliothèque vide ou introuvable : " + path
                                      : QString("%1 éléments — %2").arg(names.size()).arg(path));
    applyFilter();
}

void LibPickerDialog::applyFilter()
{
    const QString t = m_itemFilter->text();
    for (int i = 0; i < m_items->count(); ++i)
        m_items->item(i)->setHidden(!m_items->item(i)->text().contains(t, Qt::CaseInsensitive));
}

QString LibPickerDialog::selection() const
{
    if (!m_libs->currentItem() || !m_items->currentItem()) return {};
    return m_libs->currentItem()->text() + ":" + m_items->currentItem()->text();
}
