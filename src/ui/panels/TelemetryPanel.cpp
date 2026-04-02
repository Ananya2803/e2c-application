#include "ui/panels/TelemetryPanel.h"

#include "ui/theme/UiTokens.h"

#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

void increaseFontSize(QFont& font, qreal pointSizeDelta, int pixelSizeDelta) {
  if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
    return;
  }

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  }
}

QFont makeScaledFont(const QWidget* widget, qreal pointSizeDelta, bool bold) {
  QFont font = widget != nullptr ? widget->font() : QFont();
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + static_cast<int>(pointSizeDelta));
  }

  return font;
}

QFont makeTelemetryHeadingFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 1.0, true);
  return font;
}

QFont makeTelemetryValueFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 7.0, true);
  return font;
}

QFont makeTelemetryUnitFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 1.0, false);
  font.setBold(true);
  return font;
}

QFrame* makeMetricCard(const QString& title, const QString& value, const QString& unit,
                       QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);
  card->setMinimumHeight(102);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(20, 18, 20, 18);
  layout->setSpacing(10);

  auto* titleLabel = new QLabel(title, card);
  titleLabel->setFont(makeTelemetryHeadingFont(titleLabel));

  auto* valueRow = new QHBoxLayout;
  valueRow->setSpacing(6);
  valueRow->setContentsMargins(0, 0, 0, 0);

  auto* valueLabel = new QLabel(value, card);
  valueLabel->setFont(makeTelemetryValueFont(valueLabel));

  auto* unitLabel = new QLabel(unit, card);
  unitLabel->setFont(makeTelemetryUnitFont(unitLabel));
  unitLabel->setAlignment(Qt::AlignBottom | Qt::AlignLeft);

  valueRow->addWidget(valueLabel, 0, Qt::AlignBottom);
  valueRow->addWidget(unitLabel, 0, Qt::AlignBottom);
  valueRow->addStretch();

  layout->addWidget(titleLabel);
  layout->addLayout(valueRow);

  return card;
}

QFrame* makeFeedPlaceholder(const QString& leftTitle, const QString& rightTitle,
                            const QString& centerText, const QString& supportText,
                            int minimumHeight, QWidget* parent) {
  auto* frame = new QFrame(parent);
  frame->setFrameShape(QFrame::StyledPanel);
  frame->setFrameShadow(QFrame::Plain);
  frame->setLineWidth(1);
  frame->setMinimumHeight(minimumHeight);

  auto* layout = new QVBoxLayout(frame);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(0);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kCompactSpacing);

  auto* leftTitleLabel = new QLabel(leftTitle, frame);
  leftTitleLabel->setWordWrap(true);
  auto* rightTitleLabel = new QLabel(rightTitle, frame);
  rightTitleLabel->setWordWrap(true);

  QFont titleFont = makeTelemetryHeadingFont(leftTitleLabel);
  increaseFontSize(titleFont, 3.0, 3);
  leftTitleLabel->setFont(titleFont);
  rightTitleLabel->setFont(titleFont);

  headerRow->addWidget(leftTitleLabel);
  headerRow->addStretch();
  headerRow->addWidget(rightTitleLabel);

  auto* bodyLayout = new QVBoxLayout;
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(6);

  auto* centerLabel = new QLabel(centerText, frame);
  centerLabel->setWordWrap(true);
  centerLabel->setAlignment(Qt::AlignCenter);

  QFont centerFont = makeTelemetryHeadingFont(centerLabel);
  increaseFontSize(centerFont, 2.0, 2);
  centerLabel->setFont(centerFont);

  auto* supportLabel = new QLabel(supportText, frame);
  supportLabel->setWordWrap(true);
  supportLabel->setAlignment(Qt::AlignCenter);
  supportLabel->setFont(makeTelemetryUnitFont(supportLabel));

  bodyLayout->addStretch();
  bodyLayout->addWidget(centerLabel);
  bodyLayout->addWidget(supportLabel);
  bodyLayout->addStretch();

  layout->addLayout(headerRow);
  layout->addSpacing(12);
  layout->addLayout(bodyLayout, 1);

  return frame;
}

} // namespace

TelemetryPanel::TelemetryPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  auto* scrollArea = new QScrollArea(this);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);
  scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  auto* content = new QWidget(scrollArea);
  auto* contentLayout = new QVBoxLayout(content);
  contentLayout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding,
                                    theme::kPanelPadding, theme::kPanelPadding);
  contentLayout->setSpacing(theme::kPanelSpacing);

  auto* metricGrid = new QGridLayout;
  metricGrid->setContentsMargins(0, 0, 0, 0);
  metricGrid->setHorizontalSpacing(theme::kPanelContentSpacing);
  metricGrid->setVerticalSpacing(theme::kPanelContentSpacing);
  metricGrid->setColumnStretch(0, 1);
  metricGrid->setColumnStretch(1, 1);

  metricGrid->addWidget(makeMetricCard("SPEED", "--", "", content), 0, 0);
  metricGrid->addWidget(makeMetricCard("ALT", "--", "", content), 0, 1);
  metricGrid->addWidget(makeMetricCard("PITCH", "--", "", content), 1, 0);
  metricGrid->addWidget(makeMetricCard("ROLL", "--", "", content), 1, 1);

  auto* cameraFeed = makeFeedPlaceholder("CAMERA FEED", "OFFLINE", "NO VIDEO SOURCE",
                                         "Waiting for telemetry source", 320, content);
  cameraFeed->setObjectName("telemetryCameraPlaceholder");

  auto* pfdFeed = makeFeedPlaceholder("PRIMARY FLIGHT DISPLAY", "OFFLINE", "ATTITUDE / PFD",
                                      "Waiting for telemetry source", 460, content);
  pfdFeed->setObjectName("telemetryPfdPlaceholder");

  contentLayout->addLayout(metricGrid);
  contentLayout->addWidget(cameraFeed);
  contentLayout->addWidget(pfdFeed);
  contentLayout->addStretch();

  scrollArea->setWidget(content);
  layout->addWidget(scrollArea);
}

} // namespace e2c::ui::panels
