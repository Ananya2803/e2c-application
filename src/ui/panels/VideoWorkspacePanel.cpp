#include "ui/panels/VideoWorkspacePanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

QFont makeScaledFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta, bool bold) {
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

QFrame* makeFeedCard(const QString& title, const QString& assetType, const QString& status,
                     const QStringList& telemetryLines, QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);
  card->setMinimumHeight(260);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = new QLabel(QString("%1 (%2)").arg(title, assetType), card);
  titleLabel->setFont(makeScaledFont(titleLabel->font(), 1.0, 1, true));
  titleLabel->setWordWrap(true);

  auto* statusLabel = new QLabel(status, card);
  statusLabel->setFont(makeScaledFont(statusLabel->font(), 0.0, 0, true));
  statusLabel->setAlignment(Qt::AlignTop | Qt::AlignRight);

  headerRow->addWidget(titleLabel, 1);
  headerRow->addWidget(statusLabel, 0, Qt::AlignTop);

  auto* videoPlaceholder = new QLabel("VIDEO PLACEHOLDER", card);
  videoPlaceholder->setAlignment(Qt::AlignCenter);
  videoPlaceholder->setMinimumHeight(110);
  videoPlaceholder->setFrameShape(QFrame::Box);
  videoPlaceholder->setWordWrap(true);
  videoPlaceholder->setFont(makeScaledFont(videoPlaceholder->font(), 3.0, 3, true));

  auto* telemetryBlock = new QWidget(card);
  auto* telemetryLayout = new QVBoxLayout(telemetryBlock);
  telemetryLayout->setContentsMargins(0, 0, 0, 0);
  telemetryLayout->setSpacing(2);

  for (const auto& line : telemetryLines) {
    auto* lineLabel = new QLabel(line, telemetryBlock);
    lineLabel->setWordWrap(true);
    telemetryLayout->addWidget(lineLabel);
  }

  layout->addLayout(headerRow);
  layout->addWidget(videoPlaceholder, 1);
  layout->addWidget(telemetryBlock);

  return card;
}

} // namespace

VideoWorkspacePanel::VideoWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setObjectName("videoWorkspacePanel");

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("All-Domain ISR Multi-Stream", this);
  auto* statusLabel = new QLabel("Live encrypted feed", this);
  statusLabel->setAlignment(Qt::AlignVCenter | Qt::AlignRight);

  headerRow->addWidget(titleLabel);
  headerRow->addStretch();
  headerRow->addWidget(statusLabel);

  auto* feedGrid = new QGridLayout;
  feedGrid->setContentsMargins(0, 0, 0, 0);
  feedGrid->setHorizontalSpacing(theme::kPanelContentSpacing);
  feedGrid->setVerticalSpacing(theme::kPanelContentSpacing);
  feedGrid->setColumnStretch(0, 1);
  feedGrid->setColumnStretch(1, 1);
  feedGrid->setColumnStretch(2, 1);

  feedGrid->addWidget(makeFeedCard("UAV-VARUNA", "UAV", "LIVE",
                                   {"LAT: 14.76824", "LON: 74.12996", "ALT: 1200.0 m",
                                    "SPD: 10.0 kts"},
                                   this),
                      0, 0);
  feedGrid->addWidget(makeFeedCard("AFIB-01", "USV", "LIVE",
                                   {"LAT: 14.76000", "LON: 74.11000", "ALT: 0.0 m",
                                    "SPD: 0.0 kts"},
                                   this),
                      0, 1);
  feedGrid->addWidget(makeFeedCard("AUV-BEL-01", "UUV", "LIVE",
                                   {"LAT: 14.78000", "LON: 74.12000", "ALT: -45.0 m",
                                    "SPD: 0.0 kts"},
                                   this),
                      0, 2);

  layout->addLayout(headerRow);
  layout->addLayout(feedGrid);
  layout->addStretch();
}

} // namespace e2c::ui::panels
