#pragma once

#include <QDialog>

class QComboBox;
class QWidget;

class ResultDialog : public QDialog
{
public:
    explicit ResultDialog(QWidget *parent = nullptr);

    int resultCode() const noexcept;
    int reason() const noexcept;

    void accept() override;

private:
    void rebuildReasons();
    void syncFromWidgets();

    int m_resultVal = 0;
    int m_reasonVal = 0;

    QComboBox *m_result = nullptr;
    QComboBox *m_reason = nullptr;
};
