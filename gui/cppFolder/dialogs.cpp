#include "dialogs.h"

#include <QComboBox>
#include <QDateTime>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>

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

QDialogButtonBox *makeButtons(QDialog *dialog)
{
    auto *buttons = makeOwned<QDialogButtonBox>(dialog, QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return buttons;
}

QSpinBox *makeEditableIntSpin(QWidget *parent, int minVal, int maxVal, int value)
{
    auto *spin = makeOwned<QSpinBox>(parent);
    spin->setRange(minVal, maxVal);
    spin->setValue(value);
    spin->setMinimumWidth(150);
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

} // namespace

AddPlayerDialog::AddPlayerDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новый игрок");
    resize(420, 320);

    auto *form = makeLayout<QFormLayout>();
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
    resize(420, 260);

    auto *form = makeLayout<QFormLayout>();
    m_title = makeOwned<QLineEdit>(this);
    m_title->setPlaceholderText("Например: Осенний кубок");

    m_timeControl = makeOwned<QComboBox>(this);
    m_timeControl->addItems({"Блиц", "Рапид", "Классика"});
    m_timeControl->setCurrentIndex(2);

    m_system = makeOwned<QComboBox>(this);
    m_system->addItems({"Круговая", "Швейцарская", "Плей-офф"});

    m_maxPlayers = makeEditableIntSpin(this, 2, 200, 4);

    form->addRow("Название:", m_title);
    form->addRow("Контроль времени:", m_timeControl);
    form->addRow("Система:", m_system);
    form->addRow("Макс. игроков:", m_maxPlayers);

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->addLayout(form);
    layout->addWidget(makeButtons(this));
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

    QDialog::accept();
}

CreateMatchDialog::CreateMatchDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новая партия");
    resize(420, 260);

    const QDateTime now = QDateTime::currentDateTime();

    auto *form = makeLayout<QFormLayout>();
    m_tournamentId = makeEditableIntSpin(this, 0, 99999, 0);
    m_tournamentId->setSpecialValueText("вне турнира");

    m_whiteId = makeEditableIntSpin(this, 1, 99999, 1);
    m_blackId = makeEditableIntSpin(this, 1, 99999, 2);

    m_date = makeOwned<QDateEdit>(this, now.date());
    m_date->setMinimumDate(now.date());
    m_date->setDisplayFormat("dd.MM.yyyy");
    m_date->setReadOnly(false);
    m_date->setFocusPolicy(Qt::StrongFocus);

    m_time = makeOwned<QTimeEdit>(this, now.time());
    m_time->setDisplayFormat("HH:mm");
    m_time->setReadOnly(false);
    m_time->setFocusPolicy(Qt::StrongFocus);

    form->addRow("ID турнира:", m_tournamentId);
    form->addRow("ID белого:", m_whiteId);
    form->addRow("ID чёрного:", m_blackId);
    form->addRow("Дата:", m_date);
    form->addRow("Время:", m_time);

    auto *layout = makeOwned<QVBoxLayout>(this);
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

    using enum MatchResult::Result;
    m_result = makeOwned<QComboBox>(this);
    m_result->addItem("Ничья", toUnderlying(Draw));
    m_result->addItem("Победа белых", toUnderlying(WhiteWin));
    m_result->addItem("Победа чёрных", toUnderlying(BlackWin));

    m_reason = makeOwned<QComboBox>(this);
    rebuildReasons();

    form->addRow("Исход:", m_result);
    form->addRow("Причина:", m_reason);

    auto *layout = makeOwned<QVBoxLayout>(this);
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