#include "ui/widgets/Map3DWidget.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using e2c::ui::widgets::Map3DWidget;

class Map3DWidgetTests : public QObject {
  Q_OBJECT

private slots:
  void readIonTokenSkipsMissingAndBlankFiles();
};

void Map3DWidgetTests::readIonTokenSkipsMissingAndBlankFiles() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  const auto writeFile = [&dir](const QString& name, const QByteArray& content) {
    QFile file(dir.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
  };
  writeFile("blank.token", "  \n");
  writeFile("script.token", "abc';alert(1);//");
  writeFile("real.token", "  abc.def.ghi\r\n");

  QCOMPARE(Map3DWidget::readIonToken({dir.filePath("missing.token"), dir.filePath("blank.token"),
                                      dir.filePath("script.token"), dir.filePath("real.token")}),
           QString("abc.def.ghi"));
  QVERIFY(Map3DWidget::readIonToken({dir.filePath("missing.token")}).isEmpty());
}

QTEST_MAIN(Map3DWidgetTests)
#include "Map3DWidgetTests.moc"
