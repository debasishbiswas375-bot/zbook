#include "ui/SelectCompanyScreen.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QTableWidget>
#include <QVBoxLayout>
#include "core/TallyImport.h"
#include "storage/CompanyFolder.h"

namespace {
enum RowKind { RKCreate = 1, RKSpecify, RKTallyLive, RKUp, RKZBooks, RKTallyBin, RKSubFolder };
constexpr int kKindRole = Qt::UserRole;
constexpr int kPathRole = Qt::UserRole + 1;
constexpr int kNameRole = Qt::UserRole + 2;
} // namespace

SelectCompanyScreen::SelectCompanyScreen(const QString& initialPath, QWidget* parent) : Screen(parent) {
    if (!initialPath.isEmpty() && QDir(initialPath).exists()) {
        m_path = QDir(initialPath).absolutePath();
    } else if (QDir("D:/202621").exists() || QDir("D:/AAA").exists()) {
        m_path = QStringLiteral("D:/");
    } else {
        m_path = QDir::homePath();
    }

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 18, 0, 18);

    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(740);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 8);
    v->setSpacing(0);

    auto* hdr = new QLabel(tr("Select Company"));
    hdr->setObjectName("gatewayHeader");
    hdr->setAlignment(Qt::AlignCenter);
    v->addWidget(hdr);

    auto* filterWrap = new QWidget;
    auto* fv = new QVBoxLayout(filterWrap);
    fv->setContentsMargins(14, 8, 14, 6);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Type company name or number (e.g. 202621) to filter..."));
    m_filter->installEventFilter(this);
    fv->addWidget(m_filter);
    v->addWidget(filterWrap);

    m_table = new QTableWidget;
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels({tr("Data Path / Company Name"), tr("Number / Type"), tr("Status")});
    m_table->verticalHeader()->hide();
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setShowGrid(false);
    m_table->setMinimumHeight(430);

    auto* h = m_table->horizontalHeader();
    h->setSectionResizeMode(0, QHeaderView::Stretch);
    h->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    v->addWidget(m_table, 1);

    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_filter, &QLineEdit::textChanged, this, [this] { reload(); });
    connect(m_table, &QTableWidget::cellActivated, this, [this](int r, int) { activateRow(r); });
}

QList<ButtonSpec> SelectCompanyScreen::buttons() {
    return {
        ButtonSpec{"Alt+C", tr("Create Co."), QKeySequence("Alt+C"), [this] { emit createZBooksCompany(m_path); }},
        ButtonSpec{"F4",    tr("Specify Path"), QKeySequence("F4"),   [this] { specifyPath(); }},
        ButtonSpec{"Esc",   tr("Quit"),       QKeySequence(),        [this] { emit closeRequested(); }},
    };
}

void SelectCompanyScreen::onShown() {
    reload();
    m_filter->setFocus();
}

void SelectCompanyScreen::setPath(const QString& path) {
    QDir d(path);
    if (!d.exists()) return;
    m_path = d.absolutePath();
    m_filter->clear();
    reload();
}

void SelectCompanyScreen::specifyPath() {
    bool ok = false;
    const QString p = QInputDialog::getText(this, tr("Specify Path"),
        tr("Enter folder path (e.g. D:\\ or D:\\AAA):"), QLineEdit::Normal, m_path, &ok).trimmed();
    if (!ok || p.isEmpty()) return;
    if (QDir(p).exists()) setPath(p);
}

void SelectCompanyScreen::reload() {
    m_table->setRowCount(0);
    const QString q = m_filter->text().trimmed();

    auto addRow = [&](const QString& col0, const QString& col1, const QString& col2,
                      RowKind kind, const QString& path = QString(), const QString& name = QString(),
                      bool bold = false, bool enabled = true) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        auto mk = [&](const QString& txt, int align = Qt::AlignLeft) {
            auto* it = new QTableWidgetItem(txt);
            it->setTextAlignment(align | Qt::AlignVCenter);
            if (bold) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
            if (!enabled) it->setFlags(Qt::NoItemFlags);
            it->setData(kKindRole, int(kind));
            it->setData(kPathRole, path);
            it->setData(kNameRole, name);
            return it;
        };
        m_table->setItem(r, 0, mk(col0));
        m_table->setItem(r, 1, mk(col1, Qt::AlignRight));
        m_table->setItem(r, 2, mk(col2, Qt::AlignRight));
    };

    if (q.isEmpty()) {
        addRow(tr("Create Company"), QString(), tr("New ZBooks Co."), RKCreate, m_path, QString(), true);
        addRow(tr("Specify Path..."), QString(), tr("F4"), RKSpecify);
        addRow(tr("Live Sync from Running TallyPrime (Port 9000)..."), QString(), tr("Tally Connect"), RKTallyLive);
    }

    addRow(QDir::toNativeSeparators(m_path), QString(), tr("Current Path"), RKCreate, QString(), QString(), true, false);

    QDir dir(m_path);
    if (dir.cdUp()) {
        addRow(tr(".. Up"), QString(), tr("Parent Folder"), RKUp, dir.absolutePath());
    }

    const QDir root(m_path);
    for (const QFileInfo& fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString abs = fi.absoluteFilePath();
        const QString folder = fi.fileName();
        const QDir sub(abs);

        if (QFile::exists(sub.filePath(storage::CompanyFolder::manifestFileName()))) {
            if (!q.isEmpty() && !folder.contains(q, Qt::CaseInsensitive)) continue;
            addRow(folder, tr("ZBooks"), tr("Encrypted .zmeta"), RKZBooks, abs, folder, true);
        } else if (!sub.entryList({"*.1800", "*.900"}, QDir::Files).isEmpty()) {
            const QString cname = core::readTallyCompanyName(abs);
            const QString display = cname.isEmpty() ? folder : cname;
            if (!q.isEmpty() &&
                !display.contains(q, Qt::CaseInsensitive) &&
                !folder.contains(q, Qt::CaseInsensitive)) {
                continue;
            }
            addRow(display, QString("(%1)").arg(folder), tr("TallyPrime Data"), RKTallyBin, abs, display);
        } else {
            if (!q.isEmpty() && !folder.contains(q, Qt::CaseInsensitive)) continue;
            addRow(folder, tr("Folder"), QString(), RKSubFolder, abs);
        }
    }

    for (int r = 0; r < m_table->rowCount(); ++r) {
        if (m_table->item(r, 0)->flags() & Qt::ItemIsEnabled) {
            m_table->selectRow(r);
            break;
        }
    }
}

void SelectCompanyScreen::activateRow(int row) {
    if (row < 0 || row >= m_table->rowCount()) return;
    QTableWidgetItem* it = m_table->item(row, 0);
    if (!it || !(it->flags() & Qt::ItemIsEnabled)) return;

    const auto kind = static_cast<RowKind>(it->data(kKindRole).toInt());
    const QString path = it->data(kPathRole).toString();
    const QString name = it->data(kNameRole).toString();

    switch (kind) {
        case RKCreate:    emit createZBooksCompany(m_path); break;
        case RKSpecify:   specifyPath(); break;
        case RKTallyLive: emit openTallyCompany(m_path, QString()); break;
        case RKUp:
        case RKSubFolder: setPath(path); break;
        case RKZBooks:    emit openZBooksCompany(path); break;
        case RKTallyBin:  emit openTallyCompany(path, name); break;
    }
}

bool SelectCompanyScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_filter && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            const int step = (ke->key() == Qt::Key_Down) ? 1 : -1;
            int r = m_table->currentRow() + step;
            while (r >= 0 && r < m_table->rowCount()) {
                if (m_table->item(r, 0)->flags() & Qt::ItemIsEnabled) {
                    m_table->selectRow(r);
                    break;
                }
                r += step;
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            activateRow(m_table->currentRow());
            return true;
        }
    }
    return Screen::eventFilter(obj, ev);
}
