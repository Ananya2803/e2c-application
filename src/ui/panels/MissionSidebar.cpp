#include "ui/panels/MissionSidebar.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTabBar>
#include <QVBoxLayout>

#include <vector>

namespace e2c::ui::panels {

namespace {

inline constexpr int kMissionSidebarWidth = 360;

struct MissionSpec {
  QString title;
  QString assetTypeId;
  QString assetTypeLabel;
  QString waypointSummary;
  QString detailSummary;
};

QFont makeScaledFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta, bool bold) {
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

QWidget* makeMissionCard(const MissionSpec& mission, QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setProperty("assetTypeId", mission.assetTypeId);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(14, 14, 14, 14);
  layout->setSpacing(theme::kCompactSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = new QLabel(mission.title, card);
  titleLabel->setWordWrap(true);
  titleLabel->setFont(makeScaledFont(titleLabel->font(), 1.0, 1, true));

  auto* assetTypeLabel = new QLabel(mission.assetTypeLabel, card);
  assetTypeLabel->setAlignment(Qt::AlignCenter);
  assetTypeLabel->setFrameShape(QFrame::Box);
  assetTypeLabel->setMargin(4);
  assetTypeLabel->setFont(makeScaledFont(assetTypeLabel->font(), 0.0, 0, true));

  headerRow->addWidget(titleLabel, 1);
  headerRow->addWidget(assetTypeLabel, 0, Qt::AlignTop);

  auto* waypointLabel = new QLabel(mission.waypointSummary, card);
  waypointLabel->setFont(makeScaledFont(waypointLabel->font(), 0.0, 0, true));

  auto* detailLabel = new QLabel(mission.detailSummary, card);
  detailLabel->setWordWrap(true);

  layout->addLayout(headerRow);
  layout->addWidget(waypointLabel);
  layout->addWidget(detailLabel);

  return card;
}

} // namespace

MissionSidebar::MissionSidebar(QWidget* parent) : QWidget(parent) {
  setObjectName("missionSidebar");
  setFixedWidth(kMissionSidebarWidth);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("Mission Library", this);
  layout->addWidget(titleLabel);

  filterTabs_ = new QTabBar(this);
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
  layout->addWidget(filterTabs_);

  auto* scrollArea = new QScrollArea(this);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);

  auto* content = new QWidget(scrollArea);
  missionListLayout_ = new QVBoxLayout(content);
  missionListLayout_->setContentsMargins(0, 0, 0, 0);
  missionListLayout_->setSpacing(theme::kPanelContentSpacing);

  const std::vector<MissionSpec> missionSpecs = {
      {"Demo Harbor Sweep", "usv", "USV", "2 waypoints",
       "Harbor entrance sweep with a short outbound leg and return."},
      {"New Tactical Route", "uav", "UAV", "3 waypoints",
       "Low-friction patrol draft for the current aerial asset package."},
      {"Shelf Survey Track", "uuv", "UUV", "4 waypoints",
       "Underwater survey lane set with a final hold near the objective."},
  };

  for (const auto& mission : missionSpecs) {
    auto* missionCard = makeMissionCard(mission, content);
    missionCards_.append(missionCard);
    missionListLayout_->addWidget(missionCard);
  }
  missionListLayout_->addStretch();

  scrollArea->setWidget(content);
  layout->addWidget(scrollArea, 1);

  auto* createMissionButton = new QPushButton("Create New Mission", this);
  createMissionButton->setObjectName("createMissionButton");
  createMissionButton->setFixedHeight(theme::kPrimaryButtonHeight);
  helpers::applyNativeButtonSizing(createMissionButton);
  layout->addWidget(createMissionButton);

  connect(filterTabs_, &QTabBar::currentChanged, this,
          [this](int) { updateMissionVisibility(); });

  filterTabs_->setCurrentIndex(0);
  updateMissionVisibility();
}

void MissionSidebar::updateMissionVisibility() {
  if (filterTabs_ == nullptr) {
    return;
  }

  const QString assetTypeId = filterTabs_->tabData(filterTabs_->currentIndex()).toString();
  for (auto* missionCard : missionCards_) {
    if (missionCard == nullptr) {
      continue;
    }

    const QString missionAssetTypeId = missionCard->property("assetTypeId").toString();
    const bool shouldShow = assetTypeId.isEmpty() || missionAssetTypeId == assetTypeId;
    missionCard->setVisible(shouldShow);
  }
}

} // namespace e2c::ui::panels
