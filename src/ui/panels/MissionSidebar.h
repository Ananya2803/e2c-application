#pragma once

#include "domain/navigation/GeoPoint.h"
#include "ui/models/AssetLink.h"

#include <QHash>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QStackedWidget;
class QTabBar;
class QVBoxLayout;

namespace e2c::ui::models {
class FleetListModel;
} // namespace e2c::ui::models

namespace e2c::ui::panels {

struct MissionLibraryEntry {
  QString id;
  QString title;
  QString assetTypeId;
  QString assetTypeLabel;
  QString summary;
  QString detail;
};

struct MissionDraftWaypoint {
  QString commandId = "waypoint";
  double altitudeMeters = 50.0;
  double holdTimeSeconds = 0.0;
  double acceptanceRadiusMeters = 2.0;
  domain::navigation::GeoPoint location;
};

struct MissionSidebarDraft {
  QString templateId;
  QString title;
  QString assetTypeId;
  double cruiseSpeedMetersPerSecond = 15.0;
  double rtlAltitudeMeters = 50.0;
  QVector<MissionDraftWaypoint> waypoints;
  QStringList assignedAssetIds;
};

class MissionSidebar : public QWidget {
  Q_OBJECT

public:
  explicit MissionSidebar(QWidget* parent = nullptr);

  // Narrowest width that still fits the editor; 360 px is the default width.
  static constexpr int kMinimumWidth = 340;

  // Offers `model`'s assets for mission assignment, refreshed as assets are added or removed.
  void setFleetModel(const models::FleetListModel* model);
  void setAvailableAssets(const std::vector<models::AssetLink>& assets);
  void setMissionTemplates(QVector<MissionLibraryEntry> missionTemplates);
  bool isEditingMission() const;
  bool isPlotModeEnabled() const;
  void setPlotModeEnabled(bool enabled);
  void addWaypoint(double latitude, double longitude);
  MissionSidebarDraft draft() const;

signals:
  void draftChanged();
  void plotModeChanged(bool enabled);
  void uploadRequested();

private:
  void buildLibraryPage();
  void buildEditorPage();
  void rebuildLibraryCards();
  void updateMissionVisibility();
  void rebuildAssetAssignments();
  void refreshWaypointList();
  void refreshMissionStats();
  void refreshWaypointEditor();
  void refreshPlotToggleButton();
  void setSelectedWaypointIndex(int index);
  void openTemplate(const MissionLibraryEntry& missionTemplate);
  void openBlankMission();
  void closeEditor();
  void saveDraftToLibrary();
  QString currentAssetTypeId() const;

  QStackedWidget* pages_ = nullptr;
  QWidget* libraryPage_ = nullptr;
  QScrollArea* editorScrollArea_ = nullptr;
  QWidget* editorPage_ = nullptr;
  QTabBar* filterTabs_ = nullptr;
  QVBoxLayout* missionListLayout_ = nullptr;
  QLabel* missionEmptyStateLabel_ = nullptr;
  QVector<QWidget*> missionCards_;
  QPushButton* createMissionButton_ = nullptr;
  QPushButton* backButton_ = nullptr;
  QLineEdit* titleEdit_ = nullptr;
  QComboBox* assetTypeCombo_ = nullptr;
  QLabel* distanceValueLabel_ = nullptr;
  QLabel* pointCountValueLabel_ = nullptr;
  QPushButton* plotToggleButton_ = nullptr;
  QDoubleSpinBox* cruiseSpeedSpin_ = nullptr;
  QDoubleSpinBox* rtlAltitudeSpin_ = nullptr;
  QListWidget* waypointList_ = nullptr;
  QPushButton* waypointMoveUpButton_ = nullptr;
  QPushButton* waypointMoveDownButton_ = nullptr;
  QPushButton* waypointDeleteButton_ = nullptr;
  QComboBox* waypointCommandCombo_ = nullptr;
  QDoubleSpinBox* waypointAltitudeSpin_ = nullptr;
  QDoubleSpinBox* waypointHoldTimeSpin_ = nullptr;
  QDoubleSpinBox* waypointAcceptanceRadiusSpin_ = nullptr;
  QLabel* waypointLatitudeValueLabel_ = nullptr;
  QLabel* waypointLongitudeValueLabel_ = nullptr;
  QVBoxLayout* assetAssignmentLayout_ = nullptr;
  QPushButton* saveMissionButton_ = nullptr;
  QPushButton* uploadMissionButton_ = nullptr;
  QHash<QString, QCheckBox*> assetAssignmentCheckboxes_;
  QVector<MissionLibraryEntry> missionTemplates_;
  std::vector<models::AssetLink> availableAssets_;
  QVector<MissionDraftWaypoint> draftWaypoints_;
  QString currentTemplateId_;
  bool editingMission_ = false;
  bool plotModeEnabled_ = false;
  int selectedWaypointIndex_ = -1;
};

} // namespace e2c::ui::panels
