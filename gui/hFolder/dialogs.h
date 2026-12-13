#pragma once

#include <QDate>
#include <QDialog>
#include <QString>
#include <QTime>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTimeEdit;
class QWidget;

class AddPlayerDialog : public QDialog
{
public:
    explicit AddPlayerDialog(QWidget *parent = nullptr);

    const QString &lastName() const noexcept { return m_lastNameVal; }
    const QString &firstName() const noexcept { return m_firstNameVal; }
    const QString &middleName() const noexcept { return m_middleNameVal; }
    int classical() const noexcept { return m_classicalVal; }
    int rapid() const noexcept { return m_rapidVal; }
    int blitz() const noexcept { return m_blitzVal; }

protected:
    void accept() override;

private:
    QString m_lastNameVal;
    QString m_firstNameVal;
    QString m_middleNameVal;
    int m_classicalVal = 1000;
    int m_rapidVal = 1000;
    int m_blitzVal = 1000;

    QLineEdit *m_lastName = nullptr;
    QLineEdit *m_firstName = nullptr;
    QLineEdit *m_middleName = nullptr;
    QSpinBox *m_classical = nullptr;
    QSpinBox *m_rapid = nullptr;
    QSpinBox *m_blitz = nullptr;
};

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

class CreateMatchDialog : public QDialog
{
public:
    explicit CreateMatchDialog(QWidget *parent = nullptr);

    int tournamentId() const noexcept { return m_tournamentIdVal; }
    int whiteId() const noexcept { return m_whiteIdVal; }
    int blackId() const noexcept { return m_blackIdVal; }
    const QDate &date() const noexcept { return m_dateVal; }
    const QTime &time() const noexcept { return m_timeVal; }

protected:
    void accept() override;

private:
    int m_tournamentIdVal = 0;
    int m_whiteIdVal = 1;
    int m_blackIdVal = 1;
    QDate m_dateVal = QDate::currentDate();
    QTime m_timeVal = QTime::currentTime();

    QSpinBox *m_tournamentId = nullptr;
    QSpinBox *m_whiteId = nullptr;
    QSpinBox *m_blackId = nullptr;
    QDateEdit *m_date = nullptr;
    QTimeEdit *m_time = nullptr;
};

class ResultDialog : public QDialog
{
public:
    explicit ResultDialog(QWidget *parent = nullptr);

    int resultCode() const noexcept { return m_resultVal; }
    int reason() const noexcept { return m_reasonVal; }

private:
    void rebuildReasons();

    int m_resultVal = 0;
    int m_reasonVal = 6;

    QComboBox *m_result = nullptr;
    QComboBox *m_reason = nullptr;
};