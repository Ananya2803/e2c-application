#include "ui/shell/StatusStripWidget.h"

#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>

#include <algorithm>

namespace e2c::ui::shell {

namespace {

QLabel* makeSegmentLabel(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
  return label;
}

theme::Tone healthIndicatorTone(StatusStripWidget::HealthState healthState) {
  switch (healthState) {
  case StatusStripWidget::HealthState::Nominal:
    return theme::Tone::Nominal;
  case StatusStripWidget::HealthState::Degraded:
    return theme::Tone::Caution;
  case StatusStripWidget::HealthState::Offline:
    return theme::Tone::Offline;
  }

  return theme::Tone::Offline;
}

QString systemStatusText(StatusStripWidget::HealthState healthState) {
  switch (healthState) {
  case StatusStripWidget::HealthState::Nominal:
    return "System nominal";
  case StatusStripWidget::HealthState::Degraded:
    return "System degraded";
  case StatusStripWidget::HealthState::Offline:
    return "System offline";
  }

  return "System offline";
}

QFrame* makeSeparator(QWidget* parent) {
  auto* separator = new QFrame(parent);
  separator->setObjectName("statusStripSeparator");
  separator->setFrameShape(QFrame::VLine);
  separator->setFrameShadow(QFrame::Plain);
  return separator;
}

} // namespace

StatusStripWidget::StatusStripWidget(QWidget* parent) : QWidget(parent) {
  setMinimumHeight(24);
  setMaximumHeight(28);

  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(
      theme::kStatusStripHorizontalPadding, theme::kStatusStripVerticalPadding,
      theme::kStatusStripHorizontalPadding, theme::kStatusStripVerticalPadding);
  layout->setSpacing(theme::kStatusStripSpacing);

  healthIndicator_ = makeSegmentLabel("•", this);
  healthIndicator_->setObjectName("statusStripHealthIndicator");
  systemLabel_ = makeSegmentLabel("System nominal", this);
  assetsLabel_ = makeSegmentLabel("Assets: 0", this);
  statusLabel_ = makeSegmentLabel("System initialization complete", this);
  auto* buildLabel = makeSegmentLabel("E2C shell", this);
  buildLabel->setObjectName("statusStripBuildLabel");
  setHealthState(HealthState::Offline);

  layout->addWidget(healthIndicator_);
  layout->addWidget(systemLabel_);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(assetsLabel_);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(statusLabel_, 1);
  layout->addStretch();
  layout->addWidget(buildLabel);
}

void StatusStripWidget::setAssetCount(int assetCount) {
  if (assetsLabel_ == nullptr) {
    return;
  }

  assetsLabel_->setText(QString("Assets: %1").arg(std::max(assetCount, 0)));
}

void StatusStripWidget::setHealthState(HealthState healthState) {
  if (healthIndicator_ != nullptr) {
    theme::setTone(healthIndicator_, healthIndicatorTone(healthState));
  }

  if (systemLabel_ != nullptr) {
    systemLabel_->setText(systemStatusText(healthState));
  }
}

void StatusStripWidget::setStatusMessage(const QString& message) {
  if (statusLabel_ == nullptr) {
    return;
  }

  const QString trimmedMessage = message.trimmed();
  statusLabel_->setText(trimmedMessage.isEmpty() ? QString("No live command links")
                                                 : trimmedMessage);
}

} // namespace e2c::ui::shell
