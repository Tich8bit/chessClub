#include "addTournamentDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

#include "dialogUiHelpers.h"

using dialog_ui_helpers::addFormRow;
using dialog_ui_helpers::configureAlignedForm;
using dialog_ui_helpers::makeButtons;
using dialog_ui_helpers::makeEditableIntSpin;
using dialog_ui_helpers::makeLayout;
using dialog_ui_helpers::makeOwned;
using dialog_ui_helpers::makeStyledCheckBox;
using dialog_ui_helpers::maxNonRepeatingSwissRounds;

namespace {

QLabel *makeHintLabel(QWidget *parent)
{
    auto *hint = makeOwned<QLabel>(parent);
    hint->setStyleSheet("color: #b7b2c9; font-size: 12px;");
    return hint;
}

} // namespace

AddTournamentDialog::AddTournamentDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Новый турнир");
    setMinimumWidth(500);
    resize(500, 440);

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

    addFormRow(form, this, "Название:", m_title);
    addFormRow(form, this, "Контроль времени:", m_timeControl);
    addFormRow(form, this, "Система:", m_system);
    addFormRow(form, this, "Макс. игроков:", m_maxPlayers);

    buildSystemOptionWidgets();

    auto *layout = makeOwned<QVBoxLayout>(this);
    layout->setContentsMargins(24, 22, 24, 22);
    layout->setSpacing(12);
    layout->addLayout(form);
    layout->addWidget(m_options.roundRobinPanel);
    layout->addWidget(m_options.swissPanel);
    layout->addWidget(m_options.knockoutPanel);
    layout->addStretch();
    layout->addWidget(makeButtons(this, QStringLiteral("Создать")));

    QObject::connect(m_system, &QComboBox::currentIndexChanged, this, [this](int index) {
        updateSystemOptionsVisibility(index);
    });
    QObject::connect(m_maxPlayers, &QSpinBox::valueChanged, this, [this](int) {
        syncSwissRoundsConstraints();
        syncRoundRobinConstraints();
    });
    QObject::connect(m_options.avoidRematches, &QCheckBox::toggled, this, [this](bool) {
        syncSwissRoundsConstraints();
    });
    QObject::connect(m_options.alternateColors, &QCheckBox::toggled, this, [this](bool) {
        syncRoundRobinConstraints();
    });

    updateSystemOptionsVisibility(m_system->currentIndex());
    syncSwissRoundsConstraints();
    syncRoundRobinConstraints();
}

void AddTournamentDialog::buildSystemOptionWidgets()
{
    m_options.roundRobinPanel = makeOwned<QWidget>(this);
    auto *rrForm = makeLayout<QFormLayout>();
    configureAlignedForm(rrForm);
    m_options.circlesCount = makeEditableIntSpin(m_options.roundRobinPanel, 1, 10, 1);
    m_options.alternateColors = makeStyledCheckBox(m_options.roundRobinPanel, "Чередовать цвета по кругам", true);
    m_options.circlesHint = makeHintLabel(m_options.roundRobinPanel);
    addFormRow(rrForm, m_options.roundRobinPanel, "Число кругов:", m_options.circlesCount);
    addFormRow(rrForm, m_options.roundRobinPanel, "", m_options.circlesHint);
    addFormRow(rrForm, m_options.roundRobinPanel, "Цвета:", m_options.alternateColors);
    m_options.roundRobinPanel->setLayout(rrForm);

    m_options.swissPanel = makeOwned<QWidget>(this);
    auto *swForm = makeLayout<QFormLayout>();
    configureAlignedForm(swForm);
    m_options.swissRounds = makeEditableIntSpin(m_options.swissPanel, 1, 20, 3);
    m_options.avoidRematches = makeStyledCheckBox(m_options.swissPanel, "Избегать повторных встреч", true);
    m_options.swissRoundsHint = makeHintLabel(m_options.swissPanel);
    addFormRow(swForm, m_options.swissPanel, "Число туров:", m_options.swissRounds);
    addFormRow(swForm, m_options.swissPanel, "", m_options.swissRoundsHint);
    addFormRow(swForm, m_options.swissPanel, "Повторы:", m_options.avoidRematches);
    m_options.swissPanel->setLayout(swForm);

    m_options.knockoutPanel = makeOwned<QWidget>(this);
    auto *koForm = makeLayout<QFormLayout>();
    configureAlignedForm(koForm);
    m_options.thirdPlaceMatch = makeStyledCheckBox(m_options.knockoutPanel, "Матч за третье место", false);
    addFormRow(koForm, m_options.knockoutPanel, "Финал:", m_options.thirdPlaceMatch);
    m_options.knockoutPanel->setLayout(koForm);
}

void AddTournamentDialog::syncSwissRoundsConstraints()
{
    if (!m_options.swissRounds || !m_maxPlayers || !m_options.avoidRematches) {
        return;
    }

    const int players = m_maxPlayers->value();
    const bool noRematches = m_options.avoidRematches->isChecked();
    const int maxUnique = maxNonRepeatingSwissRounds(players);

    if (noRematches) {
        m_options.swissRounds->setRange(1, maxUnique);
        if (m_options.swissRounds->value() > maxUnique) {
            m_options.swissRounds->setValue(maxUnique);
        }
        if (m_options.swissRoundsHint) {
            m_options.swissRoundsHint->setText(
                QStringLiteral("Без повторов для %1 игроков доступно до %2 туров")
                    .arg(players)
                    .arg(maxUnique));
        }
    } else {
        m_options.swissRounds->setRange(1, 30);
        if (m_options.swissRoundsHint) {
            m_options.swissRoundsHint->setText(
                QStringLiteral("Повторные встречи разрешены (без повторов: до %1 туров)")
                    .arg(maxUnique));
        }
    }
}

void AddTournamentDialog::syncRoundRobinConstraints()
{
    if (!m_options.circlesCount || !m_maxPlayers || !m_options.alternateColors) {
        return;
    }

    const int players = m_maxPlayers->value();
    const bool altColors = m_options.alternateColors->isChecked();

    if (!altColors) {
        constexpr int maxWithoutColorSwap = 2;
        m_options.circlesCount->setRange(1, maxWithoutColorSwap);
        if (m_options.circlesCount->value() > maxWithoutColorSwap) {
            m_options.circlesCount->setValue(maxWithoutColorSwap);
        }
        if (m_options.circlesHint) {
            m_options.circlesHint->setText(
                QStringLiteral("Без чередования цветов доступно до %1 кругов (для %2 игроков)")
                    .arg(maxWithoutColorSwap)
                    .arg(players));
        }
    } else {
        m_options.circlesCount->setRange(1, 10);
        if (m_options.circlesHint) {
            m_options.circlesHint->setText(
                QStringLiteral("Чередование цветов включено для %1 игроков — лимита кругов нет")
                    .arg(players));
        }
    }
}

void AddTournamentDialog::updateSystemOptionsVisibility(int systemIndex)
{
    if (m_options.roundRobinPanel) {
        m_options.roundRobinPanel->setVisible(systemIndex == 0);
    }
    if (m_options.swissPanel) {
        m_options.swissPanel->setVisible(systemIndex == 1);
    }
    if (m_options.knockoutPanel) {
        m_options.knockoutPanel->setVisible(systemIndex == 2);
    }
}

void AddTournamentDialog::accept()
{
    if (m_title->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "Проверка", "Название обязательно.");
        return;
    }

    m_values.title = m_title->text().trimmed();
    m_values.timeControl = m_timeControl->currentIndex();
    m_values.system = m_system->currentIndex();
    m_values.maxPlayers = m_maxPlayers->value();

    m_values.circlesCount = m_options.circlesCount ? m_options.circlesCount->value() : 1;
    m_values.alternateColors = m_options.alternateColors ? m_options.alternateColors->isChecked() : true;
    m_values.swissRounds = m_options.swissRounds ? m_options.swissRounds->value() : 5;
    m_values.avoidRematches = m_options.avoidRematches ? m_options.avoidRematches->isChecked() : true;
    m_values.hasThirdPlaceMatch = m_options.thirdPlaceMatch ? m_options.thirdPlaceMatch->isChecked() : false;

    QDialog::accept();
}
