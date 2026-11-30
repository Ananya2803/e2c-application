#pragma once

#include <QString>
#include <QWidget>

namespace e2c::ui::panels {

// Ground sensor workspace: one tile per ground-based drone-detection sensor (acoustic array,
// micro-Doppler radar, RF detector). Each tile plays the feed found for its sensor id in the
// feed directory (e.g. `acoustic.mp4`), muted and looped; a sensor without a feed shows NO SIGNAL.
class SensorWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  // An empty `feedDirectory` uses defaultFeedDirectory().
  explicit SensorWorkspacePanel(QWidget* parent = nullptr, const QString& feedDirectory = {});

  // `sensor-feeds/` beside the executable when present, else the one in the source tree.
  static QString defaultFeedDirectory();
  // The first file named `<sensorId>.*` in `directory`, or an empty string.
  static QString findFeedFile(const QString& directory, const QString& sensorId);
};

} // namespace e2c::ui::panels
