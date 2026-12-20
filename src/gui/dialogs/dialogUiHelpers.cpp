#include "dialogUiHelpers.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>

#include <algorithm>

namespace {

constexpr const char *kAcceptButtonStyle =
    "QPushButton {"
    "  background-color: #7c5295;"
    "  color: #ffffff;"
    "  border: 1px solid #9d72b8;"
    "  border-radius: 8px;"
    "  padding: 0px;"
    "  font-weight: 600;"
    "}"
    "QPushButton:hover {"
    "  background-color: #8f62ab;"
    "}"
    "QPushButton:pressed {"
    "  background-color: #65407b;"
    "}";

constexpr const char *kCancelButtonStyle =
    "QPushButton {"
    "  background-color: #3c3a4a;"
    "  color: #e6e3f0;"
    "  border: 1px solid #59556e;"
    "  border-radius: 8px;"
    "  padding: 0px;"
    "  font-weight: 500;"
    "}"
    "QPushButton:hover {"
    "  background-color: #4b485c;"
    "}"
    "QPushButton:pressed {"
    "  background-color: #312f3d;"
    "}";

constexpr const char *kStyledCheckBoxStyle =
    "QCheckBox {"
    "  color: #f0edf7;"
    "  spacing: 10px;"
    "  font-size: 13px;"
    "}"
    "QCheckBox::indicator {"
    "  width: 20px;"
    "  height: 20px;"
    "  border-radius: 5px;"
    "  border: 2px solid #8a84a3;"
    "  background-color: #2b2938;"
    "}"
    "QCheckBox::indicator:hover {"
    "  border-color: #b58fd1;"
    "}"
    "QCheckBox::indicator:checked {"
    "  border: 2px solid #c49ce0;"
    "  background-color: #8b5cf6;"
    "}";

} // namespace

namespace dialog_ui_helpers {

int maxNonRepeatingSwissRounds(int playerCount)
{
    if (playerCount < 2) {
        return 1;
    }
    return std::max(1, playerCount - 1);
}

void styleDialogButton(QPushButton *pushBtn, bool isAccept)
{
    if (!pushBtn) {
        return;
    }
    constexpr int btnWidth = 124;
    constexpr int btnHeight = 36;

    pushBtn->setAutoDefault(false);
    pushBtn->setDefault(false);
    pushBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    pushBtn->setFixedSize(btnWidth, btnHeight);
    pushBtn->setCursor(Qt::PointingHandCursor);
    pushBtn->setStyleSheet(isAccept ? kAcceptButtonStyle : kCancelButtonStyle);
}

QWidget *makeButtons(QDialog *dialog, const QString &acceptText)
{
    auto *container = makeOwned<QWidget>(dialog);
    auto *row = makeLayout<QHBoxLayout>(container);
    row->setContentsMargins(0, 4, 0, 0);
    row->setSpacing(10);
    row->addStretch();

    auto *okBtn = makeOwned<QPushButton>(container, acceptText);
    auto *cancelBtn = makeOwned<QPushButton>(container, QStringLiteral("Отмена"));

    styleDialogButton(okBtn, true);
    styleDialogButton(cancelBtn, false);

    row->addWidget(okBtn);
    row->addWidget(cancelBtn);

    QObject::connect(okBtn, &QPushButton::clicked, dialog, &QDialog::accept);
    QObject::connect(cancelBtn, &QPushButton::clicked, dialog, &QDialog::reject);

    return container;
}

QSpinBox *makeEditableIntSpin(QWidget *parent, int minVal, int maxVal, int value)
{
    auto *spin = makeOwned<QSpinBox>(parent);
    spin->setRange(minVal, maxVal);
    spin->setValue(value);
    spin->setMinimumWidth(160);
    spin->setMinimumHeight(34);
    spin->setReadOnly(false);
    spin->setEnabled(true);
    spin->setFocusPolicy(Qt::StrongFocus);
    if (auto *lineEdit = spin->findChild<QLineEdit *>()) {
        lineEdit->setReadOnly(false);
        lineEdit->setEnabled(true);
        lineEdit->setClearButtonEnabled(false);
    }
    return spin;
}

QCheckBox *makeStyledCheckBox(QWidget *parent, const QString &text, bool checked)
{
    auto *box = makeOwned<QCheckBox>(parent, text);
    box->setChecked(checked);
    box->setMinimumHeight(30);
    box->setCursor(Qt::PointingHandCursor);
    box->setStyleSheet(kStyledCheckBoxStyle);
    return box;
}

void configureAlignedForm(QFormLayout *form)
{
    if (!form) {
        return;
    }
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(12);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
}

void addFormRow(QFormLayout *form, QWidget *parent, const QString &labelText, QWidget *field)
{
    if (!form || !field) {
        return;
    }
    auto *label = makeOwned<QLabel>(parent, labelText);
    label->setMinimumWidth(kLabelWidth);
    label->setMaximumWidth(kLabelWidth);

    if (!qobject_cast<QCheckBox *>(field) && !qobject_cast<QLabel *>(field)) {
        field->setMinimumWidth(kFieldWidth);
        field->setMaximumWidth(kFieldWidth);
    } else if (auto *hint = qobject_cast<QLabel *>(field)) {
        hint->setMinimumWidth(kFieldWidth);
        hint->setMaximumWidth(kFieldWidth);
        hint->setWordWrap(true);
    }

    form->addRow(label, field);
}

bool askRuConfirm(QWidget *parent,
                  const QString &title,
                  const QString &text,
                  const QString &yesText,
                  const QString &noText,
                  bool defaultToNo)
{
    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setText(text);
    box.setIcon(QMessageBox::Question);
    auto *yesBtn = box.addButton(yesText, QMessageBox::AcceptRole);
    auto *noBtn = box.addButton(noText, QMessageBox::RejectRole);
    box.setDefaultButton(defaultToNo ? noBtn : yesBtn);
    box.exec();
    return box.clickedButton() == yesBtn;
}

QString extractReasonText(const QString &reasonRaw, const QString &detailed)
{
    QString reason = reasonRaw.trimmed();
    if (!reason.isEmpty()) {
        return reason;
    }
    const QString trimmedDetailed = detailed.trimmed();
    if (const int openIdx = trimmedDetailed.indexOf('('); openIdx >= 0) {
        if (const int closeIdx = trimmedDetailed.lastIndexOf(')'); closeIdx > openIdx + 1) {
            reason = trimmedDetailed.mid(openIdx + 1, closeIdx - openIdx - 1).trimmed();
        }
    }
    return reason.isEmpty() ? QStringLiteral("мат") : reason;
}

} // namespace dialog_ui_helpers
