#pragma once

#include <QLabel>
#include <QWidget>

namespace e2c::ui::shell {

class StatusStripWidget : public QWidget {
public:
  explicit StatusStripWidget(QWidget* parent = nullptr);

  void setAssetCount(int assetCount);

private:
  QLabel* assetsLabel_ = nullptr;
};

} // namespace e2c::ui::shell
