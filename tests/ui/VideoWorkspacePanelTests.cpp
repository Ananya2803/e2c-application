#include "ui/panels/VideoWorkspacePanel.h"
#include "ui/widgets/VideoFeedSurface.h"

#include <QGridLayout>
#include <QLabel>
#include <QList>
#include <QPointer>
#include <QRegularExpression>
#include <QtTest/QtTest>

using e2c::ui::panels::VideoWorkspacePanel;
using e2c::ui::widgets::VideoFeedSurface;

class VideoWorkspacePanelTests : public QObject {
  Q_OBJECT

private slots:
  void resizeAcrossColumnThresholdKeepsFeedSurfaces();
};

namespace {

QList<QPointer<VideoFeedSurface>> feedSurfaces(const VideoWorkspacePanel& panel) {
  QList<QPointer<VideoFeedSurface>> surfaces;
  for (auto* surface :
       panel.findChildren<VideoFeedSurface*>(QRegularExpression("^videoFeedWidget_"))) {
    surfaces.append(surface);
  }
  return surfaces;
}

int gridColumnOf(QGridLayout* grid, const QPointer<VideoFeedSurface>& surface) {
  if (surface.isNull()) {
    return -1;
  }

  QWidget* card = surface->parentWidget();
  const int index = grid->indexOf(card);
  if (index < 0) {
    return -1;
  }

  int row = 0;
  int column = 0;
  int rowSpan = 0;
  int columnSpan = 0;
  grid->getItemPosition(index, &row, &column, &rowSpan, &columnSpan);
  return column;
}

} // namespace

void VideoWorkspacePanelTests::resizeAcrossColumnThresholdKeepsFeedSurfaces() {
  // Host the panel in a plain window so its size is set directly rather than through the
  // top-level minimum-size constraint of its own layout.
  QWidget window;
  window.resize(1600, 900);
  VideoWorkspacePanel panel(&window);
  panel.setGeometry(0, 0, 500, 800);
  panel.addExternalCameraFeed("Cam A", "srt://127.0.0.1:9000?streamid=cam-a");
  panel.addExternalCameraFeed("Cam B", "srt://127.0.0.1:9000?streamid=cam-b");
  window.show();
  QVERIFY(QTest::qWaitForWindowExposed(&window));

  const QList<QPointer<VideoFeedSurface>> before = feedSurfaces(panel);
  QCOMPARE(before.size(), 2);

  auto* grid = panel.findChild<QGridLayout*>();
  QVERIFY(grid != nullptr);
  QCOMPARE(gridColumnOf(grid, before.at(1)), 0);

  // Wide enough for more than one feed column: the second card must move next to the first.
  panel.resize(1400, 800);
  QCOMPARE(panel.width(), 1400);
  for (const auto& surface : before) {
    QVERIFY(!surface.isNull());
  }
  QTRY_COMPARE(gridColumnOf(grid, before.at(1)), 1);
  QCOMPARE(feedSurfaces(panel), before);

  // Back to a single column: the same surfaces are reflowed again, not recreated.
  panel.resize(500, 800);
  QCOMPARE(panel.width(), 500);
  for (const auto& surface : before) {
    QVERIFY(!surface.isNull());
  }
  QTRY_COMPARE(gridColumnOf(grid, before.at(1)), 0);
  QCOMPARE(feedSurfaces(panel), before);

  // A real feed-list change still rebuilds the cards.
  panel.addExternalCameraFeed("Cam C", "srt://127.0.0.1:9000?streamid=cam-c");
  QVERIFY(before.at(0).isNull());
  QCOMPARE(feedSurfaces(panel).size(), 3);
}

QTEST_MAIN(VideoWorkspacePanelTests)
#include "VideoWorkspacePanelTests.moc"
