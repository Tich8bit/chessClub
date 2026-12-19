#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QWidget;

class AddTournamentDialog : public QDialog
{
public:
    struct TournamentValues
    {
        QString title;
        int timeControl = 2;
        int system = 0;
        int maxPlayers = 8;

        int circlesCount = 1;
        bool alternateColors = true;
        int swissRounds = 5;
        bool avoidRematches = true;
        bool hasThirdPlaceMatch = false;
    };

    explicit AddTournamentDialog(QWidget *parent = nullptr);

    const QString &title() const noexcept { return m_values.title; }
    int timeControl() const noexcept { return m_values.timeControl; }
    int system() const noexcept { return m_values.system; }
    int maxPlayers() const noexcept { return m_values.maxPlayers; }

    int circlesCount() const noexcept { return m_values.circlesCount; }
    bool alternateColors() const noexcept { return m_values.alternateColors; }
    int swissRounds() const noexcept { return m_values.swissRounds; }
    bool avoidRematches() const noexcept { return m_values.avoidRematches; }
    bool hasThirdPlaceMatch() const noexcept { return m_values.hasThirdPlaceMatch; }

protected:
    void accept() override;

private:
    struct SystemOptionWidgets
    {
        QWidget *roundRobinPanel = nullptr;
        QSpinBox *circlesCount = nullptr;
        QCheckBox *alternateColors = nullptr;
        QLabel *circlesHint = nullptr;

        QWidget *swissPanel = nullptr;
        QSpinBox *swissRounds = nullptr;
        QCheckBox *avoidRematches = nullptr;
        QLabel *swissRoundsHint = nullptr;

        QWidget *knockoutPanel = nullptr;
        QCheckBox *thirdPlaceMatch = nullptr;
    };

    void buildSystemOptionWidgets();
    void updateSystemOptionsVisibility(int systemIndex);
    void syncSwissRoundsConstraints();
    void syncRoundRobinConstraints();

    TournamentValues m_values;

    QLineEdit *m_title = nullptr;
    QComboBox *m_timeControl = nullptr;
    QComboBox *m_system = nullptr;
    QSpinBox *m_maxPlayers = nullptr;

    SystemOptionWidgets m_options;
};
