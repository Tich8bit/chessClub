#include "resultDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <memory>
#include <type_traits>
#include <utility>

#include "matchResult.h"

namespace {

template <typename Enum>
constexpr auto toUnderlying(Enum value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<Enum>>(value);
#endif
}

constexpr int kTournamentFieldWidth = 270;
constexpr int kTournamentLabelWidth = 145;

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
