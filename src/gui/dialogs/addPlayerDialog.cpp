#include "addPlayerDialog.h"

#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QVBoxLayout>

#include "dialogUiHelpers.h"

using dialog_ui_helpers::configureAlignedForm;
using dialog_ui_helpers::makeButtons;
using dialog_ui_helpers::makeEditableIntSpin;
using dialog_ui_helpers::makeLayout;
using dialog_ui_helpers::makeOwned;

AddPlayerDialog::AddPlayerDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новый игрок");
    resize(420, 320);

    auto *form = makeLayout<QFormLayout>();
    configureAlignedForm(form);
    m_lastName = makeOwned<QLineEdit>(this);
    m_firstName = makeOwned<QLineEdit>(this);
    m_middleName = makeOwned<QLineEdit>(this);
    m_classical = makeEditableIntSpin(this, 0, 3500, 1200);
    m_rapid = makeEditableIntSpin(this, 0, 3500, 1200);
    m_blitz = makeEditableIntSpin(this, 0, 3500, 1200);

    form->addRow("Фамилия:", m_lastName);
    form->addRow("Имя:", m_firstName);
    form->addRow("Отчество:", m_middleName);
    form->addRow("Рейтинг (классика):", m_classical);
    form->addRow("Рейтинг (рапид):", m_rapid);
    form->addRow("Рейтинг (блиц):", m_blitz);

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    layout->addLayout(form);
    layout->addWidget(makeButtons(this, QStringLiteral("Добавить")));
}

void AddPlayerDialog::accept()
{
    if (m_lastName->text().trimmed().isEmpty() || m_firstName->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Проверка", "Фамилия и имя обязательны.");
        return;
    }

    m_lastNameVal = m_lastName->text().trimmed();
    m_firstNameVal = m_firstName->text().trimmed();
    m_middleNameVal = m_middleName->text().trimmed();
    m_classicalVal = m_classical->value();
    m_rapidVal = m_rapid->value();
    m_blitzVal = m_blitz->value();

    QDialog::accept();
}
