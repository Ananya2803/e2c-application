#pragma once

#include <QStyledItemDelegate>

namespace e2c::ui::widgets {

// Paints a FleetListModel row as a roster card: a per-asset colour stripe, the callsign and type,
// then link state, flight mode, an ARMED marker and a battery bar. Colours follow the theme.
class AssetCardDelegate : public QStyledItemDelegate {
  Q_OBJECT

public:
  using QStyledItemDelegate::QStyledItemDelegate;

  static constexpr int kCardHeight = 58;

  void paint(QPainter* painter, const QStyleOptionViewItem& option,
             const QModelIndex& index) const override;
  QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

  // Index into the theme's asset colours for `assetId`; stable across runs and row order.
  static int assetColorIndex(const QString& assetId);
};

} // namespace e2c::ui::widgets
