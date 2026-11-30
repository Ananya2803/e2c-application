#include "ui/widgets/AssetCardDelegate.h"

#include "application/fleet/FleetService.h"
#include "ui/helpers/AssetDisplay.h"
#include "ui/models/FleetListModel.h"
#include "ui/theme/Theme.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace e2c::ui::widgets {

namespace {

using models::FleetListModel;

constexpr int kCardGap = 3;
constexpr int kStripeWidth = 4;
constexpr int kPadding = 10;
constexpr int kBatteryBarWidth = 34;
constexpr int kBatteryBarHeight = 7;

QColor toneColor(theme::Tone tone, const theme::ThemeTokens& tokens) {
  switch (tone) {
  case theme::Tone::Nominal:
    return tokens.statusNominal;
  case theme::Tone::Caution:
    return tokens.statusCaution;
  case theme::Tone::Critical:
    return tokens.statusCritical;
  case theme::Tone::Accent:
    return tokens.accent;
  case theme::Tone::Offline:
  case theme::Tone::None:
    break;
  }
  return tokens.statusOffline;
}

// `from` moved `amount` of the way towards `to` (the stylesheet's accent-soft uses 0.80).
QColor blend(const QColor& from, const QColor& to, double amount) {
  return QColor::fromRgbF(float(from.redF() + (to.redF() - from.redF()) * amount),
                          float(from.greenF() + (to.greenF() - from.greenF()) * amount),
                          float(from.blueF() + (to.blueF() - from.blueF()) * amount));
}

QFont scaledFont(QFont font, qreal pointDelta, bool bold) {
  if (font.pointSizeF() > 0) {
    font.setPointSizeF(font.pointSizeF() + pointDelta);
  }
  font.setBold(bold);
  return font;
}

} // namespace

int AssetCardDelegate::assetColorIndex(const QString& assetId) {
  // FNV-1a over the id: unlike qHash it is not seeded per process, so colours stay put.
  quint32 hash = 2166136261u;
  for (const QChar ch : assetId) {
    hash = (hash ^ ch.unicode()) * 16777619u;
  }
  return static_cast<int>(hash % theme::kAssetColorCount);
}

QSize AssetCardDelegate::sizeHint(const QStyleOptionViewItem& option,
                                  const QModelIndex& index) const {
  return {QStyledItemDelegate::sizeHint(option, index).width(), kCardHeight};
}

void AssetCardDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
  const auto tokens = theme::currentThemeTokens();
  const QRectF card = QRectF(option.rect).adjusted(0, kCardGap / 2.0, 0, -kCardGap / 2.0);
  const bool selected = option.state.testFlag(QStyle::State_Selected);
  const bool hovered = option.state.testFlag(QStyle::State_MouseOver);

  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);

  // Card body with the asset's colour stripe down its left edge.
  QPainterPath body;
  body.addRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
  painter->setPen(QPen(selected ? tokens.accent : tokens.border, 1));
  painter->setBrush(selected ? blend(tokens.accent, tokens.surface, 0.80)
                             : (hovered ? tokens.raisedSurface : tokens.surface));
  painter->drawPath(body);
  painter->setClipPath(body);
  const QString assetId = index.data(FleetListModel::AssetIdRole).toString();
  painter->fillRect(QRectF(card.left(), card.top(), kStripeWidth, card.height()),
                    tokens.assetColors[static_cast<size_t>(assetColorIndex(assetId))]);
  painter->setClipping(false);

  const QRectF content = card.adjusted(kStripeWidth + kPadding, 7, -kPadding, -7);
  const qreal lineHeight = content.height() / 2.0;
  const QRectF topLine(content.left(), content.top(), content.width(), lineHeight);
  const QRectF bottomLine(content.left(), content.top() + lineHeight, content.width(), lineHeight);

  // Line 1: callsign, with the asset type as a quiet tag on the right.
  const QFont nameFont = scaledFont(option.font, 0.5, true);
  const QFont smallFont = scaledFont(option.font, -1.0, false);
  const QString typeTag = index.data(FleetListModel::AssetTypeRole).toString().toUpper();
  painter->setFont(smallFont);
  painter->setPen(tokens.textSecondary);
  const qreal typeWidth = painter->fontMetrics().horizontalAdvance(typeTag);
  painter->drawText(topLine, Qt::AlignRight | Qt::AlignVCenter, typeTag);
  painter->setFont(nameFont);
  painter->setPen(tokens.textPrimary);
  const QRectF nameRect = topLine.adjusted(0, 0, -(typeWidth + kPadding), 0);
  painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter,
                    painter->fontMetrics().elidedText(index.data(Qt::DisplayRole).toString(),
                                                      Qt::ElideRight, int(nameRect.width())));

  // Line 2: link dot and state, mode, ARMED; battery bar on the right.
  painter->setFont(smallFont);
  qreal x = bottomLine.left();
  const qreal midY = bottomLine.center().y();

  const QVariant linkStateValue = index.data(FleetListModel::LinkStateRole);
  const auto linkState = linkStateValue.isValid()
                             ? linkStateValue.value<application::fleet::LinkState>()
                             : application::fleet::LinkState::Offline;
  const QColor linkColor = toneColor(helpers::linkStateTone(linkState), tokens);
  painter->setPen(Qt::NoPen);
  painter->setBrush(linkColor);
  painter->drawEllipse(QPointF(x + 4, midY), 3.5, 3.5);
  x += 13;

  // Battery first, pinned right: it is the one figure that must always show.
  qreal rightEdge = bottomLine.right();
  const QVariant battery = index.data(FleetListModel::BatteryPercentRole);
  if (battery.isValid() && std::isfinite(battery.toDouble())) {
    const double percent = std::clamp(battery.toDouble(), 0.0, 100.0);
    const QString label = QString("%1%").arg(std::lround(percent));
    const qreal labelWidth = painter->fontMetrics().horizontalAdvance(label);
    const QRectF labelRect(bottomLine.right() - labelWidth, bottomLine.top(), labelWidth,
                           lineHeight);
    const QRectF bar(labelRect.left() - 6 - kBatteryBarWidth, midY - kBatteryBarHeight / 2.0,
                     kBatteryBarWidth, kBatteryBarHeight);
    painter->setPen(Qt::NoPen);
    painter->setBrush(tokens.border);
    painter->drawRoundedRect(bar, 2, 2);
    painter->setBrush(toneColor(helpers::batteryTone(percent), tokens));
    painter->drawRoundedRect(
        QRectF(bar.topLeft(), QSizeF(bar.width() * percent / 100.0, bar.height())), 2, 2);
    painter->setPen(tokens.textSecondary);
    painter->drawText(labelRect, Qt::AlignRight | Qt::AlignVCenter, label);
    rightEdge = bar.left() - 8;
  }

  // Then link state and ARMED; the flight mode takes what room is left, elided if need be.
  const auto drawSegment = [&](const QString& text, const QColor& color) {
    const QString shown = painter->fontMetrics().elidedText(text, Qt::ElideRight,
                                                            int(std::max<qreal>(0, rightEdge - x)));
    if (shown.isEmpty()) {
      return;
    }
    painter->setPen(color);
    const qreal width = painter->fontMetrics().horizontalAdvance(shown);
    painter->drawText(QRectF(x, bottomLine.top(), width + 1, lineHeight),
                      Qt::AlignLeft | Qt::AlignVCenter, shown);
    x += width + 8;
  };

  drawSegment(application::fleet::linkStateName(linkState), tokens.textSecondary);
  if (index.data(FleetListModel::ArmedRole).toBool()) {
    drawSegment("ARMED", tokens.statusCaution);
  }
  const QString mode = index.data(FleetListModel::FlightModeRole).toString();
  if (!mode.isEmpty()) {
    drawSegment(mode, tokens.textPrimary);
  }

  painter->restore();
}

} // namespace e2c::ui::widgets
