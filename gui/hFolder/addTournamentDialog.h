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
    explicit AddTournamentDialog(QWidget *parent = nullptr);

    const QString &title() const noexcept { return m_titleVal; }
    int timeControl() const noexcept { return m_timeControlVal; }
    int system() const noexcept { return m_systemVal; }
    int maxPlayers() const noexcept { return m_maxPlayersVal; }

    int circlesCount() const noexcept { return m_circlesCountVal; }
    bool alternateColors() const noexcept { return m_alternateColorsVal; }
    int swissRounds() const noexcept { return m_swissRoundsVal; }
    bool avoidRematches() const noexcept { return m_avoidRematchesVal; }
    bool hasThirdPlaceMatch() const noexcept { return m_hasThirdPlaceMatchVal; }

protected:
    void accept() override;

private:
    void buildSystemOptionWidgets();
    void updateSystemOptionsVisibility(int systemIndex);
    void syncSwissRoundsConstraints();
    void syncRoundRobinConstraints();

    QString m_titleVal;
    int m_timeControlVal = 2;
    int m_systemVal = 0;
    int m_maxPlayersVal = 8;

    int m_circlesCountVal = 1;
    bool m_alternateColorsVal = true;
    int m_swissRoundsVal = 5;
    bool m_avoidRematchesVal = true;
    bool m_hasThirdPlaceMatchVal = false;

    QLineEdit *m_title = nullptr;
    QComboBox *m_timeControl = nullptr;
    QComboBox *m_system = nullptr;
    QSpinBox *m_maxPlayers = nullptr;

    QWidget *m_roundRobinOptions = nullptr;
    QSpinBox *m_circlesCount = nullptr;
    QCheckBox *m_alternateColors = nullptr;
    QLabel *m_circlesHint = nullptr;

    QWidget *m_swissOptions = nullptr;
    QSpinBox *m_swissRounds = nullptr;
    QCheckBox *m_avoidRematches = nullptr;
    QLabel *m_swissRoundsHint = nullptr;

    QWidget *m_knockoutOptions = nullptr;
    QCheckBox *m_thirdPlaceMatch = nullptr;
};
