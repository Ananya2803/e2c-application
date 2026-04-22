#pragma once

#include "ui/models/AssetLink.h"

#include <QWidget>

class QGridLayout;
class QLabel;

namespace e2c::ui::panels {

class VideoWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit VideoWorkspacePanel(QWidget* parent = nullptr);

  void setAssets(const std::vector<models::AssetLink>& assets);

private:
  void rebuildFeedGrid();

  std::vector<models::AssetLink> assets_;
  QLabel* statusLabel_ = nullptr;
  QLabel* emptyStateLabel_ = nullptr;
  QGridLayout* feedGrid_ = nullptr;
};

} // namespace e2c::ui::panels
