#include "createMatchDialog.h"

#include <QDateEdit>
#include <QDateTime>
#include <QFormLayout>
#include <QMessageBox>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>

#include "dialogUiHelpers.h"

using dialog_ui_helpers::configureAlignedForm;
using dialog_ui_helpers::makeButtons;
using dialog_ui_helpers::makeEditableIntSpin;
using dialog_ui_helpers::makeLayout;
using dialog_ui_helpers::makeOwned;

CreateMatchDialog::CreateMatchDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новая партия");
    resize(420, 260);

    const QDateTime now = QDateTime::currentDateTime();

    auto *form = makeLayout<QFormLayout>();
    configureAlignedForm(form);
    m_tournamentId = makeEditableIntSpin(this, 0, 99999, 0);
    m_tournamentId->setSpecialValueText("вне турнира");

    m_whiteId = makeEditableIntSpin(this, 1, 99999, 1);
    m_blackId = makeEditableIntSpin(this, 1, 99999, 2);

    m_date = makeOwned<QDateEdit>(this, now.date());
    m_date->setMinimumDate(now.date());
    m_date->setDisplayFormat("dd.MM.yyyy");
    m_date->setMinimumHeight(34);
    m_date->setReadOnly(false);
    m_date->setFocusPolicy(Qt::StrongFocus);

    m_time = makeOwned<QTimeEdit>(this, now.time());
    m_time->setDisplayFormat("HH:mm");
    m_time->setMinimumHeight(34);
    m_time->setReadOnly(false);
    m_time->setFocusPolicy(Qt::StrongFocus);

    form->addRow("ID турнира:", m_tournamentId);
    form->addRow("ID белого:", m_whiteId);
    form->addRow("ID чёрного:", m_blackId);
    form->addRow("Дата:", m_date);
    form->addRow("Время:", m_time);

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    layout->addLayout(form);
    layout->addWidget(makeButtons(this, QStringLiteral("Создать")));
}

void CreateMatchDialog::accept()
{
    if (const QDateTime selected(m_date->date(), m_time->time());
        selected < QDateTime::currentDateTime()) {
        QMessageBox::warning(this, "Проверка времени",
                             "Нельзя назначить партию раньше текущего времени.");
        return;
    }

    m_tournamentIdVal = m_tournamentId->value();
    m_whiteIdVal = m_whiteId->value();
    m_blackIdVal = m_blackId->value();
    m_dateVal = m_date->date();
    m_timeVal = m_time->time();

    QDialog::accept();
}
