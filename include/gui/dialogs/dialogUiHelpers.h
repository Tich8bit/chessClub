#pragma once

#include <QDialog>
#include <QFormLayout>
#include <QString>
#include <QWidget>
#include <memory>
#include <type_traits>
#include <utility>

class QCheckBox;
class QPushButton;
class QSpinBox;

namespace dialog_ui_helpers {

constexpr int kFieldWidth = 270;
constexpr int kLabelWidth = 145;

template <typename Enum>
constexpr std::underlying_type_t<Enum> toUnderlying(Enum value) noexcept
{
#if defined(__cpp_lib_to_underlying) && __cpp_lib_to_underlying >= 202102L
    return std::to_underlying(value);
#else
    return static_cast<std::underlying_type_t<Enum>>(value);
#endif
}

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

int maxNonRepeatingSwissRounds(int playerCount);
void styleDialogButton(QPushButton *pushBtn, bool isAccept);
QWidget *makeButtons(QDialog *dialog, const QString &acceptText = QStringLiteral("Создать"));
QSpinBox *makeEditableIntSpin(QWidget *parent, int minVal, int maxVal, int value);
QCheckBox *makeStyledCheckBox(QWidget *parent, const QString &text, bool checked);
void configureAlignedForm(QFormLayout *form);
void addFormRow(QFormLayout *form, QWidget *parent, const QString &labelText, QWidget *field);

} // namespace dialog_ui_helpers
