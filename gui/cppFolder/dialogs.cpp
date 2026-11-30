#include "dialogs.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QTimeEdit>
#include <QVBoxLayout>

#include <memory>
#include <utility>

#include "matchResult.h"

namespace {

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

    lastName = m_lastName->text().trimmed();
    firstName = m_firstName->text().trimmed();
    middleName = m_middleName->text().trimmed();
    classical = m_classical->value();
    rapid = m_rapid->value();
    blitz = m_blitz->value();

    QDialog::accept();
}

AddCoachDialog::AddCoachDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новый тренер");
    resize(440, 390);

    auto *form = makeLayout<QFormLayout>();
    m_lastName = makeOwned<QLineEdit>(this);
    m_firstName = makeOwned<QLineEdit>(this);
    m_middleName = makeOwned<QLineEdit>(this);
    m_classical = makeEditableIntSpin(this, 0, 3500, 1500);
    m_rapid = makeEditableIntSpin(this, 0, 3500, 1500);
    m_blitz = makeEditableIntSpin(this, 0, 3500, 1500);
    m_experience = makeEditableIntSpin(this, 0, 80, 5);

    auto *specRow = makeLayout<QHBoxLayout>();
    m_classicalSpec = makeOwned<QCheckBox>(this, "Классика");
    m_classicalSpec->setChecked(true);
    m_rapidSpec = makeOwned<QCheckBox>(this, "Рапид");
    m_blitzSpec = makeOwned<QCheckBox>(this, "Блиц");
    specRow->addWidget(m_classicalSpec);
    specRow->addWidget(m_rapidSpec);
    specRow->addWidget(m_blitzSpec);
    specRow->addStretch();

    form->addRow("Фамилия:", m_lastName);
    form->addRow("Имя:", m_firstName);
    form->addRow("Отчество:", m_middleName);
    form->addRow("Рейтинг (классика):", m_classical);
    form->addRow("Рейтинг (рапид):", m_rapid);
    form->addRow("Рейтинг (блиц):", m_blitz);
    form->addRow("Стаж (лет):", m_experience);
    form->addRow("Специализации:", specRow);

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->addLayout(form);
    layout->addWidget(makeButtons(this));
}

void AddCoachDialog::accept()
{
    if (m_lastName->text().trimmed().isEmpty() || m_firstName->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Проверка", "Фамилия и имя обязательны.");
        return;
    }

    specializations.clear();
    if (m_classicalSpec->isChecked()) specializations.push_back(0);
    if (m_rapidSpec->isChecked())     specializations.push_back(1);
    if (m_blitzSpec->isChecked())     specializations.push_back(2);

    if (specializations.isEmpty()) {
        QMessageBox::warning(this, "Проверка", "Выберите хотя бы одну дисциплину специализации.");
        return;
    }

    lastName = m_lastName->text().trimmed();
    firstName = m_firstName->text().trimmed();
    middleName = m_middleName->text().trimmed();
    classical = m_classical->value();
    rapid = m_rapid->value();
    blitz = m_blitz->value();
    experience = m_experience->value();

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

    title = m_title->text().trimmed();
    timeControl = m_timeControl->currentIndex();
    system = m_system->currentIndex();
    maxPlayers = m_maxPlayers->value();

    QDialog::accept();
}

CreateMatchDialog::CreateMatchDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новая партия");
    resize(420, 260);

    auto *form = makeLayout<QFormLayout>();
    m_tournamentId = makeEditableIntSpin(this, 0, 99999, 0);
    m_tournamentId->setSpecialValueText("вне турнира");

    m_whiteId = makeEditableIntSpin(this, 1, 99999, 1);
    m_blackId = makeEditableIntSpin(this, 1, 99999, 2);

    m_date = makeOwned<QDateEdit>(this, QDate::currentDate());
    m_date->setDisplayFormat("dd.MM.yyyy");
    m_date->setReadOnly(false);
    m_date->setFocusPolicy(Qt::StrongFocus);

    m_time = makeOwned<QTimeEdit>(this, QTime::currentTime());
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
    tournamentId = m_tournamentId->value();
    whiteId = m_whiteId->value();
    blackId = m_blackId->value();
    date = m_date->date();
    time = m_time->time();

    QDialog::accept();
}

ResultDialog::ResultDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Результат партии");

    auto *form = makeLayout<QFormLayout>();

    m_result = makeOwned<QComboBox>(this);
    m_result->addItem("Ничья", static_cast<int>(MatchResult::Result::Draw));
    m_result->addItem("Победа белых", static_cast<int>(MatchResult::Result::WhiteWin));
    m_result->addItem("Победа чёрных", static_cast<int>(MatchResult::Result::BlackWin));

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
        result = m_result->currentData().toInt();
        reason = m_reason->currentData().toInt();
        QDialog::accept();
    });
    layout->addWidget(buttons);
}

void ResultDialog::rebuildReasons()
{
    if (!m_result || !m_reason) {
        return;
    }

    const int resVal = m_result->currentData().toInt();
    m_reason->clear();

    if (resVal == static_cast<int>(MatchResult::Result::Draw)) {
        m_reason->addItem("Вручную", static_cast<int>(MatchResult::Reason::Manual));
        m_reason->addItem("По соглашению", static_cast<int>(MatchResult::Reason::DrawAgreement));
        m_reason->addItem("Пат", static_cast<int>(MatchResult::Reason::Stalemate));
    } else {
        m_reason->addItem("Вручную", static_cast<int>(MatchResult::Reason::Manual));
        m_reason->addItem("Мат", static_cast<int>(MatchResult::Reason::Checkmate));
        m_reason->addItem("Сдача", static_cast<int>(MatchResult::Reason::Resignation));
        m_reason->addItem("Время вышло", static_cast<int>(MatchResult::Reason::Timeout));
    }
}