#include "ui/helpers/WidgetStyling.h"

#include <QtGlobal>
#include <QComboBox>
#include <QFont>
#include <QLabel>
#include <QPushButton>

namespace e2c::ui::helpers {

namespace {

QFont makeScaledBoldFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta) {
  font.setBold(true);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

} // namespace

QLabel* makeSectionHeading(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setFont(makeScaledBoldFont(label->font(), 2.0, 2));
  return label;
}

void applyNativeButtonSizing(QPushButton* button) {
  button->setAutoDefault(false);
  button->setDefault(false);
#ifdef Q_OS_MAC
  button->setAttribute(Qt::WA_MacSmallSize, true);
#endif
}

void applyNativeComboSizing(QComboBox* comboBox) {
#ifdef Q_OS_MAC
  comboBox->setAttribute(Qt::WA_MacSmallSize, true);
#endif
}

} // namespace e2c::ui::helpers
