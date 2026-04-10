#include "ui/shell/StatusStripWidget.h"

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

QFrame* makeSeparator(QWidget* parent) {
  auto* separator = new QFrame(parent);
  separator->setFrameShape(QFrame::VLine);
  separator->setFrameShadow(QFrame::Sunken);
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

  auto* healthIndicator = makeSegmentLabel("•", this);
  auto* systemLabel = makeSegmentLabel("System nominal", this);
  assetsLabel_ = makeSegmentLabel("Assets: 0", this);
  auto* statusLabel = makeSegmentLabel("System initialization complete", this);
  auto* buildLabel = makeSegmentLabel("E2C shell", this);

  layout->addWidget(healthIndicator);
  layout->addWidget(systemLabel);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(assetsLabel_);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(statusLabel, 1);
  layout->addStretch();
  layout->addWidget(buildLabel);
}

void StatusStripWidget::setAssetCount(int assetCount) {
  if (assetsLabel_ == nullptr) {
    return;
  }

  assetsLabel_->setText(QString("Assets: %1").arg(std::max(assetCount, 0)));
}

} // namespace e2c::ui::shell
