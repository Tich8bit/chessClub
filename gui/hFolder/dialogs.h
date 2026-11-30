#pragma once

#include <QDate>
#include <QDialog>
#include <QString>
#include <QTime>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QLineEdit;
class QSpinBox;
class QTimeEdit;

class AddPlayerDialog : public QDialog
{
public:
    explicit AddPlayerDialog(QWidget *parent = nullptr);

    QString lastName;
    QString firstName;
    QString middleName;
    int classical = 1000;
    int rapid = 1000;
    int blitz = 1000;

protected:
    void accept() override;

private:
    QLineEdit *m_lastName = nullptr;
    QLineEdit *m_firstName = nullptr;
    QLineEdit *m_middleName = nullptr;
    QSpinBox *m_classical = nullptr;
    QSpinBox *m_rapid = nullptr;
    QSpinBox *m_blitz = nullptr;
};

class AddCoachDialog : public QDialog
{
public:
    explicit AddCoachDialog(QWidget *parent = nullptr);

    QString lastName;
    QString firstName;
    QString middleName;
    int classical = 1000;
    int rapid = 1000;
    int blitz = 1000;
    int experience = 0;
    // Коды дисциплин: 0 — Классика, 1 — Рапид, 2 — Блиц
    QVector<int> specializations;

protected:
    void accept() override;

private:
    QLineEdit *m_lastName = nullptr;
    QLineEdit *m_firstName = nullptr;
    QLineEdit *m_middleName = nullptr;
    QSpinBox *m_classical = nullptr;
    QSpinBox *m_rapid = nullptr;
    QSpinBox *m_blitz = nullptr;
    QSpinBox *m_experience = nullptr;
    QCheckBox *m_classicalSpec = nullptr;
    QCheckBox *m_rapidSpec = nullptr;
    QCheckBox *m_blitzSpec = nullptr;
};

class AddTournamentDialog : public QDialog
{
public:
    explicit AddTournamentDialog(QWidget *parent = nullptr);

    QString title;
    int timeControl = 2;
    int system = 0;
    int maxPlayers = 8;

protected:
    void accept() override;

private:
    QLineEdit *m_title = nullptr;
    QComboBox *m_timeControl = nullptr;
    QComboBox *m_system = nullptr;
    QSpinBox *m_maxPlayers = nullptr;
};

class CreateMatchDialog : public QDialog
{
public:
    explicit CreateMatchDialog(QWidget *parent = nullptr);

    int tournamentId = 0;
    int whiteId = 1;
    int blackId = 1;
    QDate date = QDate::currentDate();
    QTime time = QTime::currentTime();

protected:
    void accept() override;

private:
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

    int result = 0;
    int reason = 6;

private:
    void rebuildReasons();

    QComboBox *m_result = nullptr;
    QComboBox *m_reason = nullptr;
};