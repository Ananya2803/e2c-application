#pragma once

#include <QString>

class QComboBox;
class QLabel;
class QPushButton;
class QWidget;

namespace e2c::ui::helpers {

QLabel* makeSectionHeading(const QString& text, QWidget* parent);
void applyNativeButtonSizing(QPushButton* button);
void applyNativeComboSizing(QComboBox* comboBox);

} // namespace e2c::ui::helpers
