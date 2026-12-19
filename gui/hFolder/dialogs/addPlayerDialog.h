#pragma once

#include <QDialog>
#include <QString>

class QLineEdit;
class QSpinBox;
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
