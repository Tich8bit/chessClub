#include "dialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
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

#include "matchResult.h"

namespace {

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

void styleDialogButtons(QDialogButtonBox *buttons)
{
    if (!buttons) {
        return;
    }
    constexpr int btnWidth = 124;
    constexpr int btnHeight = 36;

    for (QAbstractButton *btn : buttons->buttons()) {
        auto *pushBtn = qobject_cast<QPushButton *>(btn);
        if (!pushBtn) {
            continue;
        }
        pushBtn->setAutoDefault(false);
        pushBtn->setDefault(false);
        pushBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        pushBtn->setFixedSize(btnWidth, btnHeight);
        pushBtn->setCursor(Qt::PointingHandCursor);

        const auto role = buttons->buttonRole(btn);
        if (role == QDialogButtonBox::AcceptRole) {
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
}

QDialogButtonBox *makeButtons(QDialog *dialog)
{
    auto *buttons = makeOwned<QDialogButtonBox>(dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    styleDialogButtons(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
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
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(10);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
}

} // namespace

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
    layout->addWidget(makeButtons(this));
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

AddTournamentDialog::AddTournamentDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новый турнир");
    resize(500, 420);

    auto *form = makeLayout<QFormLayout>();
    configureAlignedForm(form);

    m_title = makeOwned<QLineEdit>(this);
    m_title->setPlaceholderText("Например: Осенний кубок");
    m_title->setMinimumHeight(34);

    m_timeControl = makeOwned<QComboBox>(this);
    m_timeControl->addItems({"Блиц", "Рапид", "Классика"});
    m_timeControl->setCurrentIndex(2);
    m_timeControl->setMinimumHeight(34);

    m_system = makeOwned<QComboBox>(this);
    m_system->addItems({"Круговая", "Швейцарская", "Плей-офф"});
    m_system->setMinimumHeight(34);

    m_maxPlayers = makeEditableIntSpin(this, 2, 200, 4);

    form->addRow("Название:", m_title);
    form->addRow("Контроль времени:", m_timeControl);
    form->addRow("Система:", m_system);
    form->addRow("Макс. игроков:", m_maxPlayers);

    buildSystemOptionWidgets();

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);
    layout->addLayout(form);
    layout->addWidget(m_roundRobinOptions);
    layout->addWidget(m_swissOptions);
    layout->addWidget(m_knockoutOptions);
    layout->addStretch();
    layout->addWidget(makeButtons(this));

    QObject::connect(m_system, &QComboBox::currentIndexChanged, this, [this](int index) {
        updateSystemOptionsVisibility(index);
    });
    QObject::connect(m_maxPlayers, &QSpinBox::valueChanged, this, [this](int) {
        syncSwissRoundsConstraints();
        syncRoundRobinConstraints();
    });
    QObject::connect(m_avoidRematches, &QCheckBox::toggled, this, [this](bool) {
        syncSwissRoundsConstraints();
    });
    QObject::connect(m_alternateColors, &QCheckBox::toggled, this, [this](bool) {
        syncRoundRobinConstraints();
    });

    updateSystemOptionsVisibility(m_system->currentIndex());
    syncSwissRoundsConstraints();
    syncRoundRobinConstraints();
}

void AddTournamentDialog::buildSystemOptionWidgets()
{
    m_roundRobinOptions = makeOwned<QWidget>(this);
    auto *rrForm = makeLayout<QFormLayout>();
    configureAlignedForm(rrForm);
    m_circlesCount = makeEditableIntSpin(m_roundRobinOptions, 1, 10, 1);
    m_alternateColors = makeStyledCheckBox(m_roundRobinOptions, "Чередовать цвета по кругам", true);
    m_circlesHint = makeOwned<QLabel>(m_roundRobinOptions);
    m_circlesHint->setStyleSheet("color: #b7b2c9; font-size: 12px;");
    rrForm->addRow("Число кругов:", m_circlesCount);
    rrForm->addRow("", m_circlesHint);
    rrForm->addRow("Цвета:", m_alternateColors);
    m_roundRobinOptions->setLayout(rrForm);

    m_swissOptions = makeOwned<QWidget>(this);
    auto *swForm = makeLayout<QFormLayout>();
    configureAlignedForm(swForm);
    m_swissRounds = makeEditableIntSpin(m_swissOptions, 1, 20, 3);
    m_avoidRematches = makeStyledCheckBox(m_swissOptions, "Избегать повторных встреч", true);
    m_swissRoundsHint = makeOwned<QLabel>(m_swissOptions);
    m_swissRoundsHint->setStyleSheet("color: #b7b2c9; font-size: 12px;");
    swForm->addRow("Число туров:", m_swissRounds);
    swForm->addRow("", m_swissRoundsHint);
    swForm->addRow("Повторы:", m_avoidRematches);
    m_swissOptions->setLayout(swForm);

    m_knockoutOptions = makeOwned<QWidget>(this);
    auto *koForm = makeLayout<QFormLayout>();
    configureAlignedForm(koForm);
    m_thirdPlaceMatch = makeStyledCheckBox(m_knockoutOptions, "Матч за третье место", false);
    koForm->addRow("Финал:", m_thirdPlaceMatch);
    m_knockoutOptions->setLayout(koForm);
}

void AddTournamentDialog::syncSwissRoundsConstraints()
{
    if (!m_swissRounds || !m_maxPlayers || !m_avoidRematches) {
        return;
    }

    const int players = m_maxPlayers->value();
    const bool noRematches = m_avoidRematches->isChecked();
    const int maxUnique = maxNonRepeatingSwissRounds(players);

    if (noRematches) {
        m_swissRounds->setRange(1, maxUnique);
        if (m_swissRounds->value() > maxUnique) {
            m_swissRounds->setValue(maxUnique);
        }
        if (m_swissRoundsHint) {
            m_swissRoundsHint->setText(
                QStringLiteral("Без повторов для %1 игроков доступно до %2 туров")
                    .arg(players)
                    .arg(maxUnique));
        }
    } else {
        m_swissRounds->setRange(1, 30);
        if (m_swissRoundsHint) {
            m_swissRoundsHint->setText(
                QStringLiteral("Повторные встречи разрешены (без повторов: до %1 туров)")
                    .arg(maxUnique));
        }
    }
}

void AddTournamentDialog::syncRoundRobinConstraints()
{
    if (!m_circlesCount || !m_maxPlayers || !m_alternateColors) {
        return;
    }

    const int players = m_maxPlayers->value();
    const bool altColors = m_alternateColors->isChecked();

    if (!altColors) {
        constexpr int maxWithoutColorSwap = 2;
        m_circlesCount->setRange(1, maxWithoutColorSwap);
        if (m_circlesCount->value() > maxWithoutColorSwap) {
            m_circlesCount->setValue(maxWithoutColorSwap);
        }
        if (m_circlesHint) {
            m_circlesHint->setText(
                QStringLiteral("Без чередования цветов доступно до %1 кругов (для %2 игроков)")
                    .arg(maxWithoutColorSwap)
                    .arg(players));
        }
    } else {
        m_circlesCount->setRange(1, 10);
        if (m_circlesHint) {
            m_circlesHint->setText(
                QStringLiteral("Чередование цветов включено для %1 игроков — лимита кругов нет")
                    .arg(players));
        }
    }
}

void AddTournamentDialog::updateSystemOptionsVisibility(int systemIndex)
{
    if (m_roundRobinOptions) {
        m_roundRobinOptions->setVisible(systemIndex == 0);
    }
    if (m_swissOptions) {
        m_swissOptions->setVisible(systemIndex == 1);
    }
    if (m_knockoutOptions) {
        m_knockoutOptions->setVisible(systemIndex == 2);
    }
}

void AddTournamentDialog::accept()
{
    if (m_title->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Проверка", "Название обязательно.");
        return;
    }

    m_titleVal = m_title->text().trimmed();
    m_timeControlVal = m_timeControl->currentIndex();
    m_systemVal = m_system->currentIndex();
    m_maxPlayersVal = m_maxPlayers->value();

    m_circlesCountVal = m_circlesCount ? m_circlesCount->value() : 1;
    m_alternateColorsVal = m_alternateColors ? m_alternateColors->isChecked() : true;
    m_swissRoundsVal = m_swissRounds ? m_swissRounds->value() : 5;
    m_avoidRematchesVal = m_avoidRematches ? m_avoidRematches->isChecked() : true;
    m_hasThirdPlaceMatchVal = m_thirdPlaceMatch ? m_thirdPlaceMatch->isChecked() : false;

    QDialog::accept();
}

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
    layout->addWidget(makeButtons(this));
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

    auto *buttons = makeButtons(this);
    QObject::connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        m_resultVal = m_result->currentData().toInt();
        m_reasonVal = m_reason->currentData().toInt();
        QDialog::accept();
    });
    layout->addWidget(buttons);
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
        m_reason->addItem("Вручную", toUnderlying(Manual));
        m_reason->addItem("По соглашению", toUnderlying(DrawAgreement));
        m_reason->addItem("Пат", toUnderlying(Stalemate));
    } else {
        m_reason->addItem("Вручную", toUnderlying(Manual));
        m_reason->addItem("Мат", toUnderlying(Checkmate));
        m_reason->addItem("Сдача", toUnderlying(Resignation));
        m_reason->addItem("Время вышло", toUnderlying(Timeout));
    }
}