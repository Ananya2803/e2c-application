#include "ui/shell/StatusStripWidget.h"

#include "ui/theme/UiTokens.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>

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
  auto* assetsLabel = makeSegmentLabel("Assets: 3", this);
  auto* statusLabel = makeSegmentLabel("System initialization complete", this);
  auto* buildLabel = makeSegmentLabel("E2C shell", this);

  layout->addWidget(healthIndicator);
  layout->addWidget(systemLabel);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(assetsLabel);
  layout->addWidget(makeSeparator(this));
  layout->addWidget(statusLabel, 1);
  layout->addStretch();
  layout->addWidget(buildLabel);
}

} // namespace e2c::ui::shell
