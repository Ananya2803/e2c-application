#include "ui/panels/MissionSidebar.h"

#include "domain/assets/AssetTypes.h"
#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QUuid>
#include <QVBoxLayout>

#include <cmath>
#include <utility>

namespace e2c::ui::panels {

namespace {

inline constexpr int kMissionSidebarWidth = 360;
inline constexpr double kDefaultWaypointAltitudeMeters = 50.0;

QFont makeScaledFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta, bool bold) {
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

double degreesToRadians(double degrees) {
  return degrees * 3.14159265358979323846 / 180.0;
}

double segmentDistanceMeters(const domain::navigation::GeoPoint& lhs,
                             const domain::navigation::GeoPoint& rhs) {
  constexpr double kEarthRadiusMeters = 6371000.0;
  const double lhsLatitudeRad = degreesToRadians(lhs.latitude);
  const double rhsLatitudeRad = degreesToRadians(rhs.latitude);
  const double deltaLatitudeRad = degreesToRadians(rhs.latitude - lhs.latitude);
  const double deltaLongitudeRad = degreesToRadians(rhs.longitude - lhs.longitude);
  const double sinHalfLatitude = std::sin(deltaLatitudeRad / 2.0);
  const double sinHalfLongitude = std::sin(deltaLongitudeRad / 2.0);
  const double haversine =
      (sinHalfLatitude * sinHalfLatitude) +
      (std::cos(lhsLatitudeRad) * std::cos(rhsLatitudeRad) * sinHalfLongitude * sinHalfLongitude);
  const double centralAngle =
      2.0 * std::atan2(std::sqrt(haversine), std::sqrt(std::max(0.0, 1.0 - haversine)));
  return kEarthRadiusMeters * centralAngle;
}

QLabel* makeValueLabel(const QString& objectName, QWidget* parent) {
  auto* label = new QLabel(parent);
  label->setObjectName(objectName);
  label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  label->setFont(makeScaledFont(label->font(), 0.0, 0, true));
  return label;
}

void clearLayout(QLayout* layout) {
  while (layout != nullptr && layout->count() > 0) {
    QLayoutItem* item = layout->takeAt(0);
    if (item == nullptr) {
      continue;
    }

    if (QWidget* widget = item->widget(); widget != nullptr) {
      widget->deleteLater();
    }

    if (QLayout* childLayout = item->layout(); childLayout != nullptr) {
      clearLayout(childLayout);
      delete childLayout;
    }

    delete item;
  }
}

QString assetTypeDisplayLabel(const QString& assetTypeId) {
  return helpers::assetTypeDisplayName(assetTypeId);
}

} // namespace

MissionSidebar::MissionSidebar(QWidget* parent) : QWidget(parent) {
  setObjectName("missionSidebar");
  setFixedWidth(kMissionSidebarWidth);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kZeroSpacing);

  pages_ = new QStackedWidget(this);
  pages_->setObjectName("missionSidebarPages");
  layout->addWidget(pages_);

  buildLibraryPage();
  buildEditorPage();
  pages_->setCurrentWidget(libraryPage_);
}

void MissionSidebar::buildLibraryPage() {
  libraryPage_ = new QWidget(pages_);

  auto* layout = new QVBoxLayout(libraryPage_);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("Mission Library", libraryPage_);
  layout->addWidget(titleLabel);

  filterTabs_ = new QTabBar(libraryPage_);
  filterTabs_->setObjectName("missionFilterTabs");
  filterTabs_->setDrawBase(false);
  filterTabs_->setExpanding(false);
  filterTabs_->addTab("All");
  filterTabs_->setTabData(0, QString());
  filterTabs_->addTab("UAV");
  filterTabs_->setTabData(1, QString("uav"));
  filterTabs_->addTab("USV");
  filterTabs_->setTabData(2, QString("usv"));
  filterTabs_->addTab("UUV");
  filterTabs_->setTabData(3, QString("uuv"));
  connect(filterTabs_, &QTabBar::currentChanged, this, [this](int) { updateMissionVisibility(); });
  layout->addWidget(filterTabs_);

  auto* scrollArea = new QScrollArea(libraryPage_);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);

  auto* content = new QWidget(scrollArea);
  missionListLayout_ = new QVBoxLayout(content);
  missionListLayout_->setContentsMargins(0, 0, 0, 0);
  missionListLayout_->setSpacing(theme::kPanelContentSpacing);
  scrollArea->setWidget(content);
  layout->addWidget(scrollArea, 1);

  createMissionButton_ = new QPushButton("Create New Mission", libraryPage_);
  createMissionButton_->setObjectName("createMissionButton");
  createMissionButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  helpers::applyNativeButtonSizing(createMissionButton_);
  connect(createMissionButton_, &QPushButton::clicked, this, &MissionSidebar::openBlankMission);
  layout->addWidget(createMissionButton_);

  pages_->addWidget(libraryPage_);

  rebuildLibraryCards();
  filterTabs_->setCurrentIndex(0);
}

void MissionSidebar::buildEditorPage() {
  editorPage_ = new QWidget(pages_);

  auto* layout = new QVBoxLayout(editorPage_);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kPanelContentSpacing);

  backButton_ = new QPushButton("Back To Library", editorPage_);
  backButton_->setObjectName("missionBackButton");
  helpers::applyNativeButtonSizing(backButton_);
  connect(backButton_, &QPushButton::clicked, this, &MissionSidebar::closeEditor);
  layout->addWidget(backButton_);

  titleEdit_ = new QLineEdit(editorPage_);
  titleEdit_->setObjectName("missionTitleEdit");
  connect(titleEdit_, &QLineEdit::textChanged, this, &MissionSidebar::draftChanged);
  layout->addWidget(titleEdit_);

  assetTypeCombo_ = new QComboBox(editorPage_);
  assetTypeCombo_->setObjectName("missionAssetTypeCombo");
  helpers::applyNativeComboSizing(assetTypeCombo_);
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    assetTypeCombo_->addItem(
        QString("Asset Type Constraint: %1").arg(QString::fromStdString(assetType.displayName)),
        QString::fromStdString(assetType.id));
  }
  connect(assetTypeCombo_, &QComboBox::currentIndexChanged, this, [this](int) {
    rebuildAssetAssignments();
    emit draftChanged();
  });
  layout->addWidget(assetTypeCombo_);

  auto* statsBox = new QGroupBox("Mission Stats", editorPage_);
  auto* statsLayout = new QGridLayout(statsBox);
  statsLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                  theme::kPanelContentPadding, theme::kPanelContentPadding);
  statsLayout->addWidget(new QLabel("Distance", statsBox), 0, 0);
  distanceValueLabel_ = makeValueLabel("missionDistanceValue", statsBox);
  statsLayout->addWidget(distanceValueLabel_, 0, 1);
  statsLayout->addWidget(new QLabel("Points", statsBox), 1, 0);
  pointCountValueLabel_ = makeValueLabel("missionPointCountValue", statsBox);
  statsLayout->addWidget(pointCountValueLabel_, 1, 1);
  layout->addWidget(statsBox);

  plotToggleButton_ = new QPushButton(editorPage_);
  plotToggleButton_->setObjectName("missionPlotToggleButton");
  plotToggleButton_->setCheckable(true);
  plotToggleButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  helpers::applyNativeButtonSizing(plotToggleButton_);
  connect(plotToggleButton_, &QPushButton::clicked, this,
          [this]() { setPlotModeEnabled(!plotModeEnabled_); });
  layout->addWidget(plotToggleButton_);

  auto* settingsBox = new QGroupBox("Mission Settings", editorPage_);
  auto* settingsLayout = new QGridLayout(settingsBox);
  settingsLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                     theme::kPanelContentPadding, theme::kPanelContentPadding);
  settingsLayout->addWidget(new QLabel("Cruise Speed", settingsBox), 0, 0);
  cruiseSpeedSpin_ = new QDoubleSpinBox(settingsBox);
  cruiseSpeedSpin_->setObjectName("missionCruiseSpeedSpin");
  cruiseSpeedSpin_->setDecimals(1);
  cruiseSpeedSpin_->setRange(0.0, 100.0);
  cruiseSpeedSpin_->setSuffix(" m/s");
  settingsLayout->addWidget(cruiseSpeedSpin_, 0, 1);

  settingsLayout->addWidget(new QLabel("RTL Altitude", settingsBox), 1, 0);
  rtlAltitudeSpin_ = new QDoubleSpinBox(settingsBox);
  rtlAltitudeSpin_->setObjectName("missionRtlAltitudeSpin");
  rtlAltitudeSpin_->setDecimals(1);
  rtlAltitudeSpin_->setRange(-100.0, 500.0);
  rtlAltitudeSpin_->setSuffix(" m");
  settingsLayout->addWidget(rtlAltitudeSpin_, 1, 1);
  connect(cruiseSpeedSpin_, &QDoubleSpinBox::valueChanged, this,
          [this](double) { emit draftChanged(); });
  connect(rtlAltitudeSpin_, &QDoubleSpinBox::valueChanged, this,
          [this](double) { emit draftChanged(); });
  layout->addWidget(settingsBox);

  auto* waypointBox = new QGroupBox("Waypoints", editorPage_);
  auto* waypointLayout = new QVBoxLayout(waypointBox);
  waypointLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                     theme::kPanelContentPadding, theme::kPanelContentPadding);
  waypointLayout->setSpacing(theme::kCompactSpacing);

  waypointList_ = new QListWidget(waypointBox);
  waypointList_->setObjectName("missionWaypointList");
  connect(waypointList_, &QListWidget::currentRowChanged, this,
          &MissionSidebar::setSelectedWaypointIndex);
  waypointLayout->addWidget(waypointList_);

  auto* waypointActionRow = new QHBoxLayout;
  waypointActionRow->setContentsMargins(0, 0, 0, 0);
  waypointActionRow->setSpacing(theme::kCompactSpacing);
  waypointMoveUpButton_ = new QPushButton("Move Up", waypointBox);
  waypointMoveUpButton_->setObjectName("missionWaypointMoveUpButton");
  helpers::applyNativeButtonSizing(waypointMoveUpButton_);
  waypointMoveDownButton_ = new QPushButton("Move Down", waypointBox);
  waypointMoveDownButton_->setObjectName("missionWaypointMoveDownButton");
  helpers::applyNativeButtonSizing(waypointMoveDownButton_);
  waypointDeleteButton_ = new QPushButton("Delete", waypointBox);
  waypointDeleteButton_->setObjectName("missionWaypointDeleteButton");
  helpers::applyNativeButtonSizing(waypointDeleteButton_);
  waypointActionRow->addWidget(waypointMoveUpButton_);
  waypointActionRow->addWidget(waypointMoveDownButton_);
  waypointActionRow->addWidget(waypointDeleteButton_);
  waypointLayout->addLayout(waypointActionRow);

  connect(waypointMoveUpButton_, &QPushButton::clicked, this, [this]() {
    const int waypointCount = static_cast<int>(draftWaypoints_.size());
    if (selectedWaypointIndex_ <= 0 || selectedWaypointIndex_ >= waypointCount) {
      return;
    }

    draftWaypoints_.swapItemsAt(selectedWaypointIndex_, selectedWaypointIndex_ - 1);
    refreshWaypointList();
    setSelectedWaypointIndex(selectedWaypointIndex_ - 1);
    emit draftChanged();
  });
  connect(waypointMoveDownButton_, &QPushButton::clicked, this, [this]() {
    const int waypointCount = static_cast<int>(draftWaypoints_.size());
    if (selectedWaypointIndex_ < 0 || selectedWaypointIndex_ >= waypointCount - 1) {
      return;
    }

    draftWaypoints_.swapItemsAt(selectedWaypointIndex_, selectedWaypointIndex_ + 1);
    refreshWaypointList();
    setSelectedWaypointIndex(selectedWaypointIndex_ + 1);
    emit draftChanged();
  });
  connect(waypointDeleteButton_, &QPushButton::clicked, this, [this]() {
    const int waypointCount = static_cast<int>(draftWaypoints_.size());
    if (selectedWaypointIndex_ < 0 || selectedWaypointIndex_ >= waypointCount) {
      return;
    }

    draftWaypoints_.removeAt(selectedWaypointIndex_);
    refreshWaypointList();
    const int nextSelectedIndex =
        std::min(selectedWaypointIndex_, static_cast<int>(draftWaypoints_.size()) - 1);
    setSelectedWaypointIndex(nextSelectedIndex);
    emit draftChanged();
  });

  auto* waypointEditorBox = new QGroupBox("Selected Waypoint", waypointBox);
  auto* waypointEditorLayout = new QGridLayout(waypointEditorBox);
  waypointEditorLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                           theme::kPanelContentPadding,
                                           theme::kPanelContentPadding);
  waypointEditorLayout->setHorizontalSpacing(theme::kCompactSpacing);
  waypointEditorLayout->setVerticalSpacing(theme::kCompactSpacing);

  waypointEditorLayout->addWidget(new QLabel("Command", waypointEditorBox), 0, 0);
  waypointCommandCombo_ = new QComboBox(waypointEditorBox);
  waypointCommandCombo_->setObjectName("missionWaypointCommandCombo");
  helpers::applyNativeComboSizing(waypointCommandCombo_);
  waypointCommandCombo_->addItem("Waypoint", "waypoint");
  waypointEditorLayout->addWidget(waypointCommandCombo_, 0, 1);

  waypointEditorLayout->addWidget(new QLabel("Altitude", waypointEditorBox), 1, 0);
  waypointAltitudeSpin_ = new QDoubleSpinBox(waypointEditorBox);
  waypointAltitudeSpin_->setObjectName("missionWaypointAltitudeSpin");
  waypointAltitudeSpin_->setDecimals(1);
  waypointAltitudeSpin_->setRange(-100.0, 500.0);
  waypointAltitudeSpin_->setSuffix(" m");
  waypointEditorLayout->addWidget(waypointAltitudeSpin_, 1, 1);

  waypointEditorLayout->addWidget(new QLabel("Hold Time", waypointEditorBox), 2, 0);
  waypointHoldTimeSpin_ = new QDoubleSpinBox(waypointEditorBox);
  waypointHoldTimeSpin_->setObjectName("missionWaypointHoldTimeSpin");
  waypointHoldTimeSpin_->setDecimals(1);
  waypointHoldTimeSpin_->setRange(0.0, 3600.0);
  waypointHoldTimeSpin_->setSuffix(" s");
  waypointEditorLayout->addWidget(waypointHoldTimeSpin_, 2, 1);

  waypointEditorLayout->addWidget(new QLabel("Accept Radius", waypointEditorBox), 3, 0);
  waypointAcceptanceRadiusSpin_ = new QDoubleSpinBox(waypointEditorBox);
  waypointAcceptanceRadiusSpin_->setObjectName("missionWaypointAcceptanceRadiusSpin");
  waypointAcceptanceRadiusSpin_->setDecimals(1);
  waypointAcceptanceRadiusSpin_->setRange(0.0, 1000.0);
  waypointAcceptanceRadiusSpin_->setSuffix(" m");
  waypointEditorLayout->addWidget(waypointAcceptanceRadiusSpin_, 3, 1);

  waypointEditorLayout->addWidget(new QLabel("Latitude", waypointEditorBox), 4, 0);
  waypointLatitudeValueLabel_ = makeValueLabel("missionWaypointLatitudeValue", waypointEditorBox);
  waypointEditorLayout->addWidget(waypointLatitudeValueLabel_, 4, 1);
  waypointEditorLayout->addWidget(new QLabel("Longitude", waypointEditorBox), 5, 0);
  waypointLongitudeValueLabel_ = makeValueLabel("missionWaypointLongitudeValue", waypointEditorBox);
  waypointEditorLayout->addWidget(waypointLongitudeValueLabel_, 5, 1);

  auto updateSelectedWaypoint = [this]() {
    if (selectedWaypointIndex_ < 0 || selectedWaypointIndex_ >= draftWaypoints_.size()) {
      return;
    }

    auto& waypoint = draftWaypoints_[selectedWaypointIndex_];
    waypoint.commandId = waypointCommandCombo_ != nullptr
                             ? waypointCommandCombo_->currentData().toString()
                             : QString("waypoint");
    waypoint.altitudeMeters =
        waypointAltitudeSpin_ != nullptr ? waypointAltitudeSpin_->value() : waypoint.altitudeMeters;
    waypoint.holdTimeSeconds = waypointHoldTimeSpin_ != nullptr ? waypointHoldTimeSpin_->value()
                                                                : waypoint.holdTimeSeconds;
    waypoint.acceptanceRadiusMeters = waypointAcceptanceRadiusSpin_ != nullptr
                                          ? waypointAcceptanceRadiusSpin_->value()
                                          : waypoint.acceptanceRadiusMeters;
    refreshWaypointList();
    emit draftChanged();
  };

  connect(waypointCommandCombo_, &QComboBox::currentIndexChanged, this,
          [updateSelectedWaypoint](int) { updateSelectedWaypoint(); });
  connect(waypointAltitudeSpin_, &QDoubleSpinBox::valueChanged, this,
          [updateSelectedWaypoint](double) { updateSelectedWaypoint(); });
  connect(waypointHoldTimeSpin_, &QDoubleSpinBox::valueChanged, this,
          [updateSelectedWaypoint](double) { updateSelectedWaypoint(); });
  connect(waypointAcceptanceRadiusSpin_, &QDoubleSpinBox::valueChanged, this,
          [updateSelectedWaypoint](double) { updateSelectedWaypoint(); });

  waypointLayout->addWidget(waypointEditorBox);
  layout->addWidget(waypointBox, 1);

  auto* assignmentBox = new QGroupBox("Add To Queue", editorPage_);
  auto* assignmentBoxLayout = new QVBoxLayout(assignmentBox);
  assignmentBoxLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                          theme::kPanelContentPadding, theme::kPanelContentPadding);
  assetAssignmentLayout_ = new QVBoxLayout;
  assetAssignmentLayout_->setContentsMargins(0, 0, 0, 0);
  assetAssignmentLayout_->setSpacing(theme::kCompactSpacing);
  assignmentBoxLayout->addLayout(assetAssignmentLayout_);
  layout->addWidget(assignmentBox);

  auto* actionRow = new QHBoxLayout;
  actionRow->setContentsMargins(0, 0, 0, 0);
  actionRow->setSpacing(theme::kCompactSpacing);
  saveMissionButton_ = new QPushButton("Save To Lib", editorPage_);
  saveMissionButton_->setObjectName("missionSaveButton");
  helpers::applyNativeButtonSizing(saveMissionButton_);
  uploadMissionButton_ = new QPushButton("Upload MAVLink", editorPage_);
  uploadMissionButton_->setObjectName("missionUploadButton");
  helpers::applyNativeButtonSizing(uploadMissionButton_);
  connect(saveMissionButton_, &QPushButton::clicked, this, &MissionSidebar::saveDraftToLibrary);
  connect(uploadMissionButton_, &QPushButton::clicked, this, &MissionSidebar::uploadRequested);
  actionRow->addWidget(saveMissionButton_);
  actionRow->addWidget(uploadMissionButton_);
  layout->addLayout(actionRow);

  pages_->addWidget(editorPage_);
  refreshPlotToggleButton();
  refreshWaypointList();
  refreshWaypointEditor();
  rebuildAssetAssignments();
}

void MissionSidebar::setAvailableAssets(const std::vector<models::AssetLink>& assets) {
  availableAssets_ = assets;
  rebuildAssetAssignments();
  emit draftChanged();
}

void MissionSidebar::setMissionTemplates(QVector<MissionLibraryEntry> missionTemplates) {
  missionTemplates_ = std::move(missionTemplates);
  rebuildLibraryCards();
}

bool MissionSidebar::isEditingMission() const {
  return editingMission_;
}

bool MissionSidebar::isPlotModeEnabled() const {
  return plotModeEnabled_;
}

void MissionSidebar::setPlotModeEnabled(bool enabled) {
  const bool nextEnabled = editingMission_ ? enabled : false;
  if (plotModeEnabled_ == nextEnabled) {
    refreshPlotToggleButton();
    return;
  }

  plotModeEnabled_ = nextEnabled;
  refreshPlotToggleButton();
  emit plotModeChanged(plotModeEnabled_);
}

void MissionSidebar::addWaypoint(double latitude, double longitude) {
  if (!editingMission_) {
    return;
  }

  MissionDraftWaypoint waypoint;
  waypoint.altitudeMeters = kDefaultWaypointAltitudeMeters;
  waypoint.location = {latitude, longitude, waypoint.altitudeMeters};
  draftWaypoints_.append(waypoint);
  refreshWaypointList();
  setSelectedWaypointIndex(draftWaypoints_.size() - 1);
  emit draftChanged();
}

MissionSidebarDraft MissionSidebar::draft() const {
  MissionSidebarDraft missionDraft;
  missionDraft.templateId = currentTemplateId_;
  missionDraft.title = titleEdit_ != nullptr ? titleEdit_->text().trimmed() : QString();
  missionDraft.assetTypeId = currentAssetTypeId();
  missionDraft.cruiseSpeedMetersPerSecond =
      cruiseSpeedSpin_ != nullptr ? cruiseSpeedSpin_->value() : 15.0;
  missionDraft.rtlAltitudeMeters = rtlAltitudeSpin_ != nullptr ? rtlAltitudeSpin_->value() : 50.0;
  missionDraft.waypoints = draftWaypoints_;

  for (auto checkboxIt = assetAssignmentCheckboxes_.cbegin();
       checkboxIt != assetAssignmentCheckboxes_.cend(); ++checkboxIt) {
    if (checkboxIt.value() != nullptr && checkboxIt.value()->isChecked()) {
      missionDraft.assignedAssetIds.append(checkboxIt.key());
    }
  }

  return missionDraft;
}

void MissionSidebar::rebuildLibraryCards() {
  if (missionListLayout_ == nullptr) {
    return;
  }

  clearLayout(missionListLayout_);
  missionCards_.clear();
  missionEmptyStateLabel_ = nullptr;

  for (const auto& missionTemplate : missionTemplates_) {
    auto* card = new QFrame(libraryPage_);
    card->setProperty("assetTypeId", missionTemplate.assetTypeId);
    card->setFrameShape(QFrame::StyledPanel);
    card->setFrameShadow(QFrame::Plain);
    card->setLineWidth(1);

    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(12, 12, 12, 12);
    cardLayout->setSpacing(theme::kCompactSpacing);

    auto* openButton = new QPushButton(missionTemplate.title, card);
    openButton->setObjectName(QString("missionLibraryCard_%1").arg(missionTemplate.id));
    openButton->setCursor(Qt::PointingHandCursor);
    openButton->setFlat(true);
    openButton->setFont(makeScaledFont(openButton->font(), 1.0, 1, true));
    openButton->setStyleSheet("text-align: left;");
    connect(openButton, &QPushButton::clicked, this,
            [this, missionTemplate]() { openTemplate(missionTemplate); });

    auto* summaryLabel = new QLabel(
        QString("%1 | %2").arg(missionTemplate.assetTypeLabel, missionTemplate.summary), card);
    auto* detailLabel = new QLabel(missionTemplate.detail, card);
    summaryLabel->setWordWrap(true);
    detailLabel->setWordWrap(true);

    cardLayout->addWidget(openButton);
    cardLayout->addWidget(summaryLabel);
    cardLayout->addWidget(detailLabel);

    missionCards_.append(card);
    missionListLayout_->addWidget(card);
  }

  missionEmptyStateLabel_ =
      new QLabel("No saved missions yet. Create one to start planning.", libraryPage_);
  missionEmptyStateLabel_->setObjectName("missionLibraryEmptyStateLabel");
  missionEmptyStateLabel_->setWordWrap(true);
  missionListLayout_->addWidget(missionEmptyStateLabel_);
  missionListLayout_->addStretch();
  updateMissionVisibility();
}

void MissionSidebar::updateMissionVisibility() {
  if (filterTabs_ == nullptr) {
    return;
  }

  const QString assetTypeId = filterTabs_->tabData(filterTabs_->currentIndex()).toString();
  bool hasVisibleMission = false;
  for (auto* missionCard : missionCards_) {
    if (missionCard == nullptr) {
      continue;
    }

    const bool isVisible =
        assetTypeId.isEmpty() || missionCard->property("assetTypeId").toString() == assetTypeId;
    missionCard->setVisible(isVisible);
    hasVisibleMission = hasVisibleMission || isVisible;
  }

  if (missionEmptyStateLabel_ != nullptr) {
    missionEmptyStateLabel_->setVisible(!hasVisibleMission);
  }
}

void MissionSidebar::rebuildAssetAssignments() {
  if (assetAssignmentLayout_ == nullptr) {
    return;
  }

  QStringList checkedAssetIds;
  for (auto checkboxIt = assetAssignmentCheckboxes_.cbegin();
       checkboxIt != assetAssignmentCheckboxes_.cend(); ++checkboxIt) {
    if (checkboxIt.value() != nullptr && checkboxIt.value()->isChecked()) {
      checkedAssetIds.append(checkboxIt.key());
    }
  }

  clearLayout(assetAssignmentLayout_);
  assetAssignmentCheckboxes_.clear();

  int addedCount = 0;
  const QString assetTypeId = currentAssetTypeId();
  for (const auto& asset : availableAssets_) {
    if (!assetTypeId.isEmpty() && asset.assetTypeId != assetTypeId) {
      continue;
    }

    auto* checkbox = new QCheckBox(
        QString("%1 (standby)").arg(asset.callsign.isEmpty() ? asset.id : asset.callsign),
        editorPage_);
    checkbox->setObjectName(QString("missionAssetAssignment_%1").arg(asset.id));
    checkbox->setChecked(checkedAssetIds.contains(asset.id));
    connect(checkbox, &QCheckBox::toggled, this, [this](bool) { emit draftChanged(); });
    assetAssignmentCheckboxes_.insert(asset.id, checkbox);
    assetAssignmentLayout_->addWidget(checkbox);
    ++addedCount;
  }

  if (addedCount == 0) {
    assetAssignmentLayout_->addWidget(new QLabel("No matching assets available.", editorPage_));
  }

  assetAssignmentLayout_->addStretch();
}

void MissionSidebar::refreshWaypointList() {
  if (waypointList_ == nullptr) {
    return;
  }

  const int preservedSelectedIndex =
      waypointList_->currentRow() >= 0 ? waypointList_->currentRow() : selectedWaypointIndex_;
  const QSignalBlocker blocker(waypointList_);
  waypointList_->clear();

  for (int index = 0; index < draftWaypoints_.size(); ++index) {
    const auto& waypoint = draftWaypoints_.at(index);
    auto* item = new QListWidgetItem(QString("WP %1  %2, %3")
                                         .arg(index + 1)
                                         .arg(waypoint.location.latitude, 0, 'f', 5)
                                         .arg(waypoint.location.longitude, 0, 'f', 5),
                                     waypointList_);
    item->setToolTip(QString("Alt %1 m | Hold %2 s | Radius %3 m")
                         .arg(waypoint.altitudeMeters, 0, 'f', 1)
                         .arg(waypoint.holdTimeSeconds, 0, 'f', 1)
                         .arg(waypoint.acceptanceRadiusMeters, 0, 'f', 1));
  }

  if (preservedSelectedIndex >= draftWaypoints_.size()) {
    selectedWaypointIndex_ = draftWaypoints_.size() - 1;
  } else {
    selectedWaypointIndex_ = preservedSelectedIndex;
  }

  if (selectedWaypointIndex_ >= 0 && selectedWaypointIndex_ < waypointList_->count()) {
    waypointList_->setCurrentRow(selectedWaypointIndex_);
  }

  refreshMissionStats();
  refreshWaypointEditor();
}

void MissionSidebar::refreshMissionStats() {
  if (distanceValueLabel_ == nullptr || pointCountValueLabel_ == nullptr) {
    return;
  }

  double totalDistanceMeters = 0.0;
  for (int index = 1; index < draftWaypoints_.size(); ++index) {
    totalDistanceMeters += segmentDistanceMeters(draftWaypoints_.at(index - 1).location,
                                                 draftWaypoints_.at(index).location);
  }

  distanceValueLabel_->setText(QString("%1 km").arg(totalDistanceMeters / 1000.0, 0, 'f', 1));
  pointCountValueLabel_->setText(QString("%1 WP").arg(draftWaypoints_.size()));
}

void MissionSidebar::refreshWaypointEditor() {
  const bool hasSelection =
      selectedWaypointIndex_ >= 0 && selectedWaypointIndex_ < draftWaypoints_.size();

  if (waypointMoveUpButton_ != nullptr) {
    waypointMoveUpButton_->setEnabled(hasSelection && selectedWaypointIndex_ > 0);
  }
  if (waypointMoveDownButton_ != nullptr) {
    waypointMoveDownButton_->setEnabled(hasSelection &&
                                        selectedWaypointIndex_ < draftWaypoints_.size() - 1);
  }
  if (waypointDeleteButton_ != nullptr) {
    waypointDeleteButton_->setEnabled(hasSelection);
  }
  if (waypointCommandCombo_ != nullptr) {
    waypointCommandCombo_->setEnabled(hasSelection);
  }
  if (waypointAltitudeSpin_ != nullptr) {
    waypointAltitudeSpin_->setEnabled(hasSelection);
  }
  if (waypointHoldTimeSpin_ != nullptr) {
    waypointHoldTimeSpin_->setEnabled(hasSelection);
  }
  if (waypointAcceptanceRadiusSpin_ != nullptr) {
    waypointAcceptanceRadiusSpin_->setEnabled(hasSelection);
  }

  if (!hasSelection) {
    if (waypointLatitudeValueLabel_ != nullptr) {
      waypointLatitudeValueLabel_->setText("--");
    }
    if (waypointLongitudeValueLabel_ != nullptr) {
      waypointLongitudeValueLabel_->setText("--");
    }
    return;
  }

  const auto& waypoint = draftWaypoints_.at(selectedWaypointIndex_);
  if (waypointCommandCombo_ != nullptr) {
    const QSignalBlocker blocker(waypointCommandCombo_);
    const int index = waypointCommandCombo_->findData(waypoint.commandId);
    waypointCommandCombo_->setCurrentIndex(index >= 0 ? index : 0);
  }
  if (waypointAltitudeSpin_ != nullptr) {
    const QSignalBlocker blocker(waypointAltitudeSpin_);
    waypointAltitudeSpin_->setValue(waypoint.altitudeMeters);
  }
  if (waypointHoldTimeSpin_ != nullptr) {
    const QSignalBlocker blocker(waypointHoldTimeSpin_);
    waypointHoldTimeSpin_->setValue(waypoint.holdTimeSeconds);
  }
  if (waypointAcceptanceRadiusSpin_ != nullptr) {
    const QSignalBlocker blocker(waypointAcceptanceRadiusSpin_);
    waypointAcceptanceRadiusSpin_->setValue(waypoint.acceptanceRadiusMeters);
  }
  if (waypointLatitudeValueLabel_ != nullptr) {
    waypointLatitudeValueLabel_->setText(QString::number(waypoint.location.latitude, 'f', 6));
  }
  if (waypointLongitudeValueLabel_ != nullptr) {
    waypointLongitudeValueLabel_->setText(QString::number(waypoint.location.longitude, 'f', 6));
  }
}

void MissionSidebar::refreshPlotToggleButton() {
  if (plotToggleButton_ == nullptr) {
    return;
  }

  plotToggleButton_->setChecked(plotModeEnabled_);
  plotToggleButton_->setText(plotModeEnabled_ ? "[ ON ] Click Map To Add Waypoints"
                                              : "[ OFF ] Enable Map Click Plotting");
}

void MissionSidebar::setSelectedWaypointIndex(int index) {
  selectedWaypointIndex_ = index;
  refreshWaypointEditor();
}

void MissionSidebar::openTemplate(const MissionLibraryEntry& missionTemplate) {
  editingMission_ = true;
  currentTemplateId_ = missionTemplate.id;
  draftWaypoints_.clear();
  selectedWaypointIndex_ = -1;

  if (titleEdit_ != nullptr) {
    titleEdit_->setText(missionTemplate.title);
  }
  if (assetTypeCombo_ != nullptr) {
    const int assetTypeIndex = assetTypeCombo_->findData(missionTemplate.assetTypeId);
    if (assetTypeIndex >= 0) {
      assetTypeCombo_->setCurrentIndex(assetTypeIndex);
    }
  }
  if (cruiseSpeedSpin_ != nullptr) {
    cruiseSpeedSpin_->setValue(missionTemplate.assetTypeId == "uav"   ? 15.0
                               : missionTemplate.assetTypeId == "usv" ? 8.0
                                                                      : 4.0);
  }
  if (rtlAltitudeSpin_ != nullptr) {
    rtlAltitudeSpin_->setValue(missionTemplate.assetTypeId == "uav" ? 50.0 : 0.0);
  }

  rebuildAssetAssignments();
  refreshWaypointList();
  refreshPlotToggleButton();
  if (pages_ != nullptr && editorPage_ != nullptr) {
    pages_->setCurrentWidget(editorPage_);
  }
  emit draftChanged();
}

void MissionSidebar::openBlankMission() {
  MissionLibraryEntry blankTemplate{"blank-mission", "New Mission", "uav",
                                    "UAV",           "0 waypoints", "Blank mission draft."};
  openTemplate(blankTemplate);
}

void MissionSidebar::closeEditor() {
  editingMission_ = false;
  setPlotModeEnabled(false);
  draftWaypoints_.clear();
  selectedWaypointIndex_ = -1;
  if (pages_ != nullptr && libraryPage_ != nullptr) {
    pages_->setCurrentWidget(libraryPage_);
  }
  emit draftChanged();
}

void MissionSidebar::saveDraftToLibrary() {
  MissionLibraryEntry savedTemplate;
  savedTemplate.id = currentTemplateId_.isEmpty()
                         ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                         : currentTemplateId_;
  savedTemplate.title = titleEdit_ != nullptr && !titleEdit_->text().trimmed().isEmpty()
                            ? titleEdit_->text().trimmed()
                            : QString("Untitled Mission");
  savedTemplate.assetTypeId = currentAssetTypeId();
  savedTemplate.assetTypeLabel = assetTypeDisplayLabel(savedTemplate.assetTypeId);
  savedTemplate.summary = QString("%1 waypoint%2")
                              .arg(draftWaypoints_.size())
                              .arg(draftWaypoints_.size() == 1 ? "" : "s");
  savedTemplate.detail =
      QString("Saved mission draft for %1.").arg(savedTemplate.assetTypeLabel.toLower());

  bool updatedExisting = false;
  for (auto& missionTemplate : missionTemplates_) {
    if (missionTemplate.id == savedTemplate.id) {
      missionTemplate = savedTemplate;
      updatedExisting = true;
      break;
    }
  }

  if (!updatedExisting) {
    missionTemplates_.prepend(savedTemplate);
  }

  currentTemplateId_ = savedTemplate.id;
  rebuildLibraryCards();
}

QString MissionSidebar::currentAssetTypeId() const {
  if (assetTypeCombo_ == nullptr || assetTypeCombo_->currentIndex() < 0) {
    return QString();
  }

  return assetTypeCombo_->currentData().toString();
}

} // namespace e2c::ui::panels
