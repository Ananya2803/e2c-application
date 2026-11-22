#include "ui/helpers/WidgetStyling.h"

#include <QFont>
#include <QtTest>

class WidgetStylingTests : public QObject {
  Q_OBJECT

private slots:
  void scalesPointSizedFontAndSetsBold();
  void scalesPixelSizedFontAndSetsBold();
};

void WidgetStylingTests::scalesPointSizedFontAndSetsBold() {
  QFont font;
  font.setPointSizeF(10.0);
  font.setBold(false);

  const QFont scaled = e2c::ui::helpers::makeScaledBoldFont(font, 4.0, 7);

  QVERIFY(scaled.bold());
  QCOMPARE(scaled.pointSizeF(), 14.0);
  QVERIFY(!font.bold());
  QCOMPARE(font.pointSizeF(), 10.0);
}

void WidgetStylingTests::scalesPixelSizedFontAndSetsBold() {
  QFont font;
  font.setPixelSize(12);
  font.setBold(false);

  const QFont scaled = e2c::ui::helpers::makeScaledBoldFont(font, 4.0, 3);

  QVERIFY(scaled.bold());
  QCOMPARE(scaled.pixelSize(), 15);
}

QTEST_MAIN(WidgetStylingTests)

#include "WidgetStylingTests.moc"
