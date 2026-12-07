#include "ui/LedgerListScreen.h"
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>
#include "storage/CompanySession.h"
#include "ui/CreateLedgerScreen.h"
#include "ui/ReportScreens.h"

LedgerListScreen::LedgerListScreen(storage::CompanySession* session, Mode mode, QWidget* parent)
    : Screen(parent), m_session(session), m_mode(mode) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 24, 0, 0);
    auto* box = new QFrame;
    box->setObjectName("gatewayBox");
    box->setFixedWidth(560);
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    auto* header = new QLabel(m_mode == Mode::ViewAccount
        ? tr("Select Ledger (Account Books)")
        : tr("List of Ledgers (Alter)"));
    header->setObjectName("gatewayHeader");
    header->setAlignment(Qt::AlignCenter);
    v->addWidget(header);

    auto* filterWrap = new QWidget;
    auto* fv = new QVBoxLayout(filterWrap);
    fv->setContentsMargins(10, 8, 10, 8);
    m_filter = new QLineEdit;
    m_filter->setPlaceholderText(tr("Type ledger or group name to filter..."));
    m_filter->installEventFilter(this);
    fv->addWidget(m_filter);
    v->addWidget(filterWrap);

    m_list = new QListWidget;
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setMinimumHeight(400);
    v->addWidget(m_list);
    outer->addWidget(box, 0, Qt::AlignHCenter | Qt::AlignTop);
    outer->addStretch(1);

    connect(m_filter, &QLineEdit::textChanged, this, &LedgerListScreen::applyFilter);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { openCurrent(); });
}

QString LedgerListScreen::title() const {
    return m_mode == Mode::ViewAccount ? tr("Select Ledger") : tr("List of Ledgers");
}

QList<ButtonSpec> LedgerListScreen::buttons() {
    return {
        ButtonSpec{"Alt+C", tr("Create"), QKeySequence("Alt+C"),
                   [this] { emit openScreen(new CreateLedgerScreen(m_session)); }},
        ButtonSpec{"Esc",   tr("Quit"),   QKeySequence(),
                   [this] { emit closeRequested(); }},
    };
}

void LedgerListScreen::onShown() {
    m_allLedgers = m_session->ledgers().list();
    applyFilter(m_filter->text());
    m_filter->setFocus();
}

void LedgerListScreen::applyFilter(const QString& text) {
    const QString q = text.trimmed();
    m_visibleLedgers.clear();
    m_list->clear();
    for (const core::Ledger& l : m_allLedgers) {
        core::Group g;
        m_session->groups().find(l.groupId, &g);
        if (!q.isEmpty() &&
            !l.name.contains(q, Qt::CaseInsensitive) &&
            !g.name.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        m_visibleLedgers.push_back(l);
        m_list->addItem(QString("%1      (%2)").arg(l.name, g.name));
    }
    if (m_list->count() > 0) m_list->setCurrentRow(0);
}

void LedgerListScreen::openCurrent() {
    const int i = m_list->currentRow();
    if (i < 0 || i >= m_visibleLedgers.size()) return;
    if (m_mode == Mode::ViewAccount) {
        emit openScreen(new LedgerAccountScreen(m_session, m_visibleLedgers[i].id));
    } else {
        emit openScreen(new CreateLedgerScreen(m_session, &m_visibleLedgers[i]));
    }
}

bool LedgerListScreen::eventFilter(QObject* obj, QEvent* ev) {
    if (obj == m_filter && ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(ev);
        if (ke->key() == Qt::Key_Down || ke->key() == Qt::Key_Up) {
            if (m_list->count() > 0) {
                const int step = (ke->key() == Qt::Key_Down) ? 1 : -1;
                const int next = qBound(0, m_list->currentRow() + step, m_list->count() - 1);
                m_list->setCurrentRow(next);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            openCurrent();
            return true;
        }
    }
    return Screen::eventFilter(obj, ev);
}
