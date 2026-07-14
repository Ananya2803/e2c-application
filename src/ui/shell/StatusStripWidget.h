#pragma once

#include <QLabel>
#include <QWidget>

namespace e2c::ui::shell {

class StatusStripWidget : public QWidget {
public:
  enum class HealthState { Nominal, Degraded, Offline };

  explicit StatusStripWidget(QWidget* parent = nullptr);

  void setAssetCount(int assetCount);
  void setHealthState(HealthState healthState);
  void setStatusMessage(const QString& message);

private:
  QLabel* healthIndicator_ = nullptr;
  QLabel* systemLabel_ = nullptr;
  QLabel* assetsLabel_ = nullptr;
  QLabel* statusLabel_ = nullptr;
};

} // namespace e2c::ui::shell
