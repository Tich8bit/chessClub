#pragma once

#include <QDialog>

class QComboBox;
class QWidget;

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
