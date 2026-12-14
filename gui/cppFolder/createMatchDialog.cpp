#include "createMatchDialog.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDateEdit>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <memory>
#include <type_traits>
#include <utility>

namespace {

constexpr int kTournamentFieldWidth = 270;
constexpr int kTournamentLabelWidth = 145;

template <typename Enum>
constexpr auto toUnderlying(Enum e) noexcept
{
#if __cplusplus >= 202302L
    return std::to_underlying(e);
#else
    return static_cast<std::underlying_type_t<Enum>>(e);
#endif
}

template <typename T, typename Parent, typename... Args>
T *makeOwned(Parent *parent, Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)..., parent);
    return ptr.release();
}

template <typename T, typename... Args>
T *makeLayout(Args &&...args)
{
    auto ptr = std::make_unique<T>(std::forward<Args>(args)...);
    return ptr.release();
}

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

    if (isAccept) {
        pushBtn->setStyleSheet(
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
            "}");
    } else {
        pushBtn->setStyleSheet(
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
            "}");
    }
}

QWidget *makeButtons(QDialog *dialog, const QString &acceptText = QStringLiteral("Создать"))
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
    box->setStyleSheet(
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
        "}");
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

void addTournamentRow(QFormLayout *form, QWidget *parent, const QString &labelText, QWidget *field)
{
    if (!form || !field) {
        return;
    }
    auto *label = makeOwned<QLabel>(parent, labelText);
    label->setMinimumWidth(kTournamentLabelWidth);
    label->setMaximumWidth(kTournamentLabelWidth);

    if (!qobject_cast<QCheckBox *>(field) && !qobject_cast<QLabel *>(field)) {
        field->setMinimumWidth(kTournamentFieldWidth);
        field->setMaximumWidth(kTournamentFieldWidth);
    } else if (auto *hint = qobject_cast<QLabel *>(field)) {
        hint->setMinimumWidth(kTournamentFieldWidth);
        hint->setMaximumWidth(kTournamentFieldWidth);
        hint->setWordWrap(true);
    }

    form->addRow(label, field);
}

} // namespace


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
