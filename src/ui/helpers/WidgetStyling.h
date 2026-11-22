#pragma once

#include <QFont>
#include <QString>

class QComboBox;
class QLabel;
class QPushButton;
class QWidget;

namespace e2c::ui::helpers {

// Returns a bold copy of `font`, grown by pointSizeDelta (point-sized fonts) or
// pixelSizeDelta (pixel-sized fonts).
QFont makeScaledBoldFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta);
QLabel* makeSectionHeading(const QString& text, QWidget* parent);
void applyNativeButtonSizing(QPushButton* button);
void applyNativeComboSizing(QComboBox* comboBox);

} // namespace e2c::ui::helpers
