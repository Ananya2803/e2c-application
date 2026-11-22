#pragma once

#include "ui/models/AssetLink.h"

#include <QWidget>
#include <vector>

class QFrame;
class QGridLayout;
class QLabel;
class QPushButton;
class QResizeEvent;
class QScrollArea;

namespace e2c::ui::models {
class FleetListModel;
} // namespace e2c::ui::models

namespace e2c::ui::panels {

class VideoWorkspacePanel : public QWidget {
  Q_OBJECT

public:
  explicit VideoWorkspacePanel(QWidget* parent = nullptr);

  void addExternalCameraFeed(const QString& displayName, const QString& streamUrl);
  // Shows a feed for each of `model`'s assets, rebuilt when assets are added, removed, or their
  // link details (such as the stream URL) change. Telemetry updates do not rebuild the feeds.
  void setFleetModel(const models::FleetListModel* model);
  void setAssets(const std::vector<models::AssetLink>& assets);

signals:
  void addExternalCameraRequested();

protected:
  void resizeEvent(QResizeEvent* event) override;

private:
  struct ExternalCameraFeed {
    QString id;
    QString displayName;
    QString streamUrl;
  };

  int feedColumnCount() const;
  void rebuildFeedGrid();
  void reflowFeedGrid();

  std::vector<models::AssetLink> assets_;
  std::vector<ExternalCameraFeed> externalCameraFeeds_;
  QPushButton* addExternalCameraButton_ = nullptr;
  QLabel* statusLabel_ = nullptr;
  QLabel* emptyStateLabel_ = nullptr;
  QScrollArea* feedScrollArea_ = nullptr;
  QGridLayout* feedGrid_ = nullptr;
  std::vector<QFrame*> feedCards_;
  int lastFeedColumnCount_ = 0;
};

} // namespace e2c::ui::panels
