#include "addTournamentDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <memory>
#include <utility>

namespace {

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

    addTournamentRow(form, this, "Название:", m_title);
    addTournamentRow(form, this, "Контроль времени:", m_timeControl);
    addTournamentRow(form, this, "Система:", m_system);
    addTournamentRow(form, this, "Макс. игроков:", m_maxPlayers);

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
    m_options.circlesHint = makeOwned<QLabel>(m_options.roundRobinPanel);
    m_options.circlesHint->setStyleSheet("color: #b7b2c9; font-size: 12px;");
    addTournamentRow(rrForm, m_options.roundRobinPanel, "Число кругов:", m_options.circlesCount);
    addTournamentRow(rrForm, m_options.roundRobinPanel, "", m_options.circlesHint);
    addTournamentRow(rrForm, m_options.roundRobinPanel, "Цвета:", m_options.alternateColors);
    m_options.roundRobinPanel->setLayout(rrForm);

    m_options.swissPanel = makeOwned<QWidget>(this);
    auto *swForm = makeLayout<QFormLayout>();
    configureAlignedForm(swForm);
    m_options.swissRounds = makeEditableIntSpin(m_options.swissPanel, 1, 20, 3);
    m_options.avoidRematches = makeStyledCheckBox(m_options.swissPanel, "Избегать повторных встреч", true);
    m_options.swissRoundsHint = makeOwned<QLabel>(m_options.swissPanel);
    m_options.swissRoundsHint->setStyleSheet("color: #b7b2c9; font-size: 12px;");
    addTournamentRow(swForm, m_options.swissPanel, "Число туров:", m_options.swissRounds);
    addTournamentRow(swForm, m_options.swissPanel, "", m_options.swissRoundsHint);
    addTournamentRow(swForm, m_options.swissPanel, "Повторы:", m_options.avoidRematches);
    m_options.swissPanel->setLayout(swForm);

    m_options.knockoutPanel = makeOwned<QWidget>(this);
    auto *koForm = makeLayout<QFormLayout>();
    configureAlignedForm(koForm);
    m_options.thirdPlaceMatch = makeStyledCheckBox(m_options.knockoutPanel, "Матч за третье место", false);
    addTournamentRow(koForm, m_options.knockoutPanel, "Финал:", m_options.thirdPlaceMatch);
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
