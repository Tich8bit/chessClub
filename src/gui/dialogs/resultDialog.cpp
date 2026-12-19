#include "resultDialog.h"

#include <QComboBox>
#include <QFormLayout>
#include <QVBoxLayout>

#include "dialogUiHelpers.h"
#include "matchResult.h"

using dialog_ui_helpers::configureAlignedForm;
using dialog_ui_helpers::makeButtons;
using dialog_ui_helpers::makeLayout;
using dialog_ui_helpers::makeOwned;
using dialog_ui_helpers::toUnderlying;

ResultDialog::ResultDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Результат партии");

    auto *form = makeLayout<QFormLayout>();
    configureAlignedForm(form);

    using enum MatchResult::Result;
    m_result = makeOwned<QComboBox>(this);
    m_result->addItem("Ничья", toUnderlying(Draw));
    m_result->addItem("Победа белых", toUnderlying(WhiteWin));
    m_result->addItem("Победа чёрных", toUnderlying(BlackWin));
    m_result->setMinimumHeight(34);

    m_reason = makeOwned<QComboBox>(this);
    m_reason->setMinimumHeight(34);
    rebuildReasons();

    form->addRow("Исход:", m_result);
    form->addRow("Причина:", m_reason);

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    layout->addLayout(form);

    QObject::connect(m_result, &QComboBox::currentIndexChanged, this, [this](int) {
        rebuildReasons();
    });

    auto *buttons = makeButtons(this, QStringLiteral("Сохранить"));
    layout->addWidget(buttons);

    QObject::connect(m_reason, &QComboBox::currentIndexChanged, this, [this](int) {
        syncFromWidgets();
    });

    syncFromWidgets();
}

void ResultDialog::syncFromWidgets()
{
    if (m_result && m_result->currentData().isValid()) {
        m_resultVal = m_result->currentData().toInt();
    }
    if (m_reason && m_reason->currentData().isValid()) {
        m_reasonVal = m_reason->currentData().toInt();
    }
}

int ResultDialog::resultCode() const noexcept
{
    if (m_result && m_result->currentData().isValid()) {
        return m_result->currentData().toInt();
    }
    return m_resultVal;
}

int ResultDialog::reason() const noexcept
{
    if (m_reason && m_reason->currentData().isValid()) {
        return m_reason->currentData().toInt();
    }
    return m_reasonVal;
}

void ResultDialog::accept()
{
    syncFromWidgets();
    QDialog::accept();
}

void ResultDialog::rebuildReasons()
{
    if (!m_result || !m_reason) {
        return;
    }

    using enum MatchResult::Reason;
    const int resVal = m_result->currentData().toInt();
    m_reason->clear();

    if (resVal == toUnderlying(MatchResult::Result::Draw)) {
        m_reason->addItem("По соглашению", toUnderlying(DrawAgreement));
        m_reason->addItem("Пат", toUnderlying(Stalemate));
    } else {
        m_reason->addItem("Мат", toUnderlying(Checkmate));
        m_reason->addItem("Сдача", toUnderlying(Resignation));
        m_reason->addItem("Время вышло", toUnderlying(Timeout));
    }

    if (m_reason->count() > 0 && m_reason->currentIndex() < 0) {
        m_reason->setCurrentIndex(0);
    }
    syncFromWidgets();
}
