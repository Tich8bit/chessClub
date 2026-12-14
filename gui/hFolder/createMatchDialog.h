#pragma once

#include <QDate>
#include <QDialog>
#include <QTime>

class QDateEdit;
class QSpinBox;
class QTimeEdit;
class QWidget;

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
