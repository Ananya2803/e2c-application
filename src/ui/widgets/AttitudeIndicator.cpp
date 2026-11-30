#include "ui/widgets/AttitudeIndicator.h"

#include <algorithm>
#include <cmath>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPen>
#include <QPolygonF>
#include <QTimer>

namespace e2c::ui::widgets {

namespace {

constexpr int kAnimationIntervalMs = 16;
constexpr double kAnimationSmoothing = 0.28;
constexpr double kAnimationSettledDeg = 0.05;
constexpr double kPitchLadderSpanDeg = 45.0;
constexpr double kMaximumDialSide = 340.0;

std::optional<double> finiteOrNullopt(std::optional<double> value) {
  if (value.has_value() && !std::isfinite(*value)) {
    return std::nullopt;
  }
  return value;
}

const QColor kBezelFill(13, 17, 23);
const QColor kBezelEdge(58, 66, 78);
const QColor kCompassBand(22, 27, 34);
const QColor kTickColor(201, 211, 224);
const QColor kSkyHigh(20, 76, 140);
const QColor kSkyLow(82, 166, 232);
const QColor kGroundHigh(112, 148, 62);
const QColor kGroundLow(46, 72, 28);
const QColor kHorizonLine(245, 248, 252);
const QColor kLadderColor(238, 243, 250);
const QColor kSymbolColor(255, 183, 40);
const QColor kPointerColor(233, 76, 60);
const QColor kOutlineColor(10, 13, 18);
const QColor kNoDataFill(27, 32, 39);
const QColor kMutedText(138, 150, 166);
const QColor kPrimaryText(236, 241, 247);

double normalizeDegrees(double degrees) {
  double normalized = std::fmod(degrees, 360.0);
  if (normalized < 0.0) {
    normalized += 360.0;
  }
  return normalized;
}

// Signed difference from `from` to `to` taking the short way round the circle.
double shortestAngularDelta(double from, double to) {
  double delta = std::fmod(to - from, 360.0);
  if (delta > 180.0) {
    delta -= 360.0;
  } else if (delta < -180.0) {
    delta += 360.0;
  }
  return delta;
}

QFont makeDialFont(const QFont& baseFont, double pixelSize, bool bold) {
  QFont font = baseFont;
  font.setBold(bold);
  font.setPixelSize(std::max(7, static_cast<int>(std::round(pixelSize))));
  return font;
}

QString formatAngle(const std::optional<double>& degrees) {
  if (!degrees.has_value()) {
    return "--";
  }
  return QString("%1%2").arg(*degrees, 0, 'f', 1).arg(QChar(0x00B0));
}

QString formatHeading(const std::optional<double>& degrees) {
  if (!degrees.has_value()) {
    return "---";
  }

  const int rounded = static_cast<int>(std::lround(normalizeDegrees(*degrees))) % 360;
  return QString("%1").arg(rounded, 3, 10, QChar('0'));
}

// Rotating compass card plus the fixed index mark that reads yaw off it.
void drawCompassCard(QPainter& painter, const QFont& baseFont, double radius, double yawDeg,
                     bool hasData) {
  const double bandOuter = radius * 0.97;
  const double bandInner = radius * 0.80;
  const double bandWidth = bandOuter - bandInner;

  painter.setPen(QPen(kBezelEdge, std::max(1.0, radius * 0.012)));
  painter.setBrush(kBezelFill);
  painter.drawEllipse(QPointF(0.0, 0.0), radius, radius);

  QPainterPath bandPath;
  bandPath.addEllipse(QPointF(0.0, 0.0), bandOuter, bandOuter);
  bandPath.addEllipse(QPointF(0.0, 0.0), bandInner, bandInner);
  painter.setPen(Qt::NoPen);
  painter.setBrush(kCompassBand);
  painter.drawPath(bandPath);

  static const char* const kCardinalLabels[] = {"N", "03", "06", "E", "12", "15",
                                                "S", "21", "24", "W", "30", "33"};
  const QColor tickColor = hasData ? kTickColor : kTickColor.darker(190);

  painter.save();
  painter.rotate(-yawDeg);

  for (int tick = 0; tick < 72; ++tick) {
    const double bearing = tick * 5.0;
    const bool isCardinal = tick % 6 == 0;
    const bool isMajor = tick % 2 == 0;
    const double length =
        isCardinal ? bandWidth * 0.52 : (isMajor ? bandWidth * 0.34 : bandWidth * 0.2);

    painter.save();
    painter.rotate(bearing);
    painter.setPen(QPen(tickColor, isCardinal ? std::max(1.5, radius * 0.016)
                                              : std::max(1.0, radius * 0.008)));
    painter.drawLine(QPointF(0.0, -bandOuter + bandWidth * 0.08),
                     QPointF(0.0, -bandOuter + bandWidth * 0.08 + length));
    painter.restore();
  }

  const QFont labelFont = makeDialFont(baseFont, bandWidth * 0.52, true);
  painter.setFont(labelFont);
  painter.setPen(hasData ? kPrimaryText : kMutedText);

  for (int label = 0; label < 12; ++label) {
    const double labelRadius = bandInner + bandWidth * 0.28;
    painter.save();
    painter.rotate(label * 30.0);
    const QRectF labelRect(-bandWidth, -labelRadius - bandWidth * 0.35, bandWidth * 2.0,
                           bandWidth * 0.7);
    painter.drawText(labelRect, Qt::AlignCenter, kCardinalLabels[label]);
    painter.restore();
  }

  painter.restore();

  // Fixed index triangle at the twelve o'clock position.
  QPolygonF index;
  index << QPointF(0.0, -bandInner - bandWidth * 0.05)
        << QPointF(-bandWidth * 0.26, -bandOuter + bandWidth * 0.02)
        << QPointF(bandWidth * 0.26, -bandOuter + bandWidth * 0.02);
  painter.setPen(QPen(kOutlineColor, std::max(1.0, radius * 0.008)));
  painter.setBrush(hasData ? kSymbolColor : kMutedText);
  painter.drawPolygon(index);
}

void drawAttitudeBall(QPainter& painter, const QFont& baseFont, double ballRadius, double rollDeg,
                      double pitchDeg) {
  const double pixelsPerDegree = ballRadius / kPitchLadderSpanDeg;

  painter.save();

  QPainterPath ballPath;
  ballPath.addEllipse(QPointF(0.0, 0.0), ballRadius, ballRadius);
  painter.setClipPath(ballPath);

  painter.rotate(-rollDeg);
  painter.translate(0.0, pitchDeg * pixelsPerDegree);

  const double reach = ballRadius * 6.0;

  QLinearGradient skyGradient(0.0, -ballRadius * 1.7, 0.0, 0.0);
  skyGradient.setColorAt(0.0, kSkyHigh);
  skyGradient.setColorAt(1.0, kSkyLow);
  painter.setPen(Qt::NoPen);
  painter.setBrush(skyGradient);
  painter.drawRect(QRectF(-reach, -reach, reach * 2.0, reach));

  QLinearGradient groundGradient(0.0, 0.0, 0.0, ballRadius * 1.7);
  groundGradient.setColorAt(0.0, kGroundHigh);
  groundGradient.setColorAt(1.0, kGroundLow);
  painter.setBrush(groundGradient);
  painter.drawRect(QRectF(-reach, 0.0, reach * 2.0, reach));

  // Pitch ladder: full rungs every ten degrees, half rungs every five.
  const QFont ladderFont = makeDialFont(baseFont, ballRadius * 0.115, true);
  painter.setFont(ladderFont);
  const double labelWidth = ballRadius * 0.34;
  const double labelHeight = ballRadius * 0.18;

  for (int ladderDeg = -90; ladderDeg <= 90; ladderDeg += 5) {
    if (ladderDeg == 0) {
      continue;
    }

    const double y = -ladderDeg * pixelsPerDegree;
    if (std::abs(y - pitchDeg * pixelsPerDegree) > ballRadius * 1.6) {
      continue;
    }

    const bool isMajor = ladderDeg % 10 == 0;
    const double halfWidth = isMajor ? ballRadius * 0.30 : ballRadius * 0.15;

    painter.setPen(QPen(kLadderColor, std::max(1.0, ballRadius * (isMajor ? 0.022 : 0.014))));
    painter.drawLine(QPointF(-halfWidth, y), QPointF(halfWidth, y));

    if (!isMajor) {
      continue;
    }

    const QString text = QString::number(ladderDeg);
    painter.setPen(kLadderColor);
    painter.drawText(QRectF(-halfWidth - ballRadius * 0.05 - labelWidth, y - labelHeight / 2.0,
                            labelWidth, labelHeight),
                     Qt::AlignRight | Qt::AlignVCenter, text);
    painter.drawText(
        QRectF(halfWidth + ballRadius * 0.05, y - labelHeight / 2.0, labelWidth, labelHeight),
        Qt::AlignLeft | Qt::AlignVCenter, text);
  }

  painter.setPen(QPen(kHorizonLine, std::max(1.5, ballRadius * 0.026)));
  painter.drawLine(QPointF(-reach, 0.0), QPointF(reach, 0.0));

  painter.restore();
}

// Bank scale riding on the ball, read against the fixed pointer above it.
void drawRollScale(QPainter& painter, double ballRadius, double rollDeg) {
  static const double kRollTicks[] = {-60.0, -45.0, -30.0, -20.0, -10.0, 0.0,
                                      10.0,  20.0,  30.0,  45.0,  60.0};

  painter.save();
  painter.rotate(-rollDeg);

  for (const double tick : kRollTicks) {
    const bool isMajor = std::abs(tick) < 0.5 || std::abs(std::fmod(tick, 30.0)) < 0.5;
    const double length = isMajor ? ballRadius * 0.11 : ballRadius * 0.065;

    painter.save();
    painter.rotate(tick);
    painter.setPen(QPen(kHorizonLine, std::max(1.0, ballRadius * (isMajor ? 0.024 : 0.016))));
    painter.drawLine(QPointF(0.0, -ballRadius * 0.99), QPointF(0.0, -ballRadius * 0.99 + length));
    painter.restore();
  }

  painter.restore();
}

void drawRollPointer(QPainter& painter, double ballRadius) {
  QPolygonF pointer;
  pointer << QPointF(0.0, -ballRadius * 0.845) << QPointF(-ballRadius * 0.062, -ballRadius * 0.985)
          << QPointF(ballRadius * 0.062, -ballRadius * 0.985);

  painter.setPen(QPen(kOutlineColor, std::max(1.0, ballRadius * 0.012)));
  painter.setBrush(kPointerColor);
  painter.drawPolygon(pointer);
}

// Fixed aircraft reference: wings plus a nose chevron, outlined so it stays
// readable against both the sky and the ground.
void drawAircraftSymbol(QPainter& painter, double ballRadius) {
  QPainterPath symbol;
  symbol.moveTo(-ballRadius * 0.62, ballRadius * 0.10);
  symbol.lineTo(-ballRadius * 0.62, 0.0);
  symbol.lineTo(-ballRadius * 0.24, 0.0);

  symbol.moveTo(ballRadius * 0.62, ballRadius * 0.10);
  symbol.lineTo(ballRadius * 0.62, 0.0);
  symbol.lineTo(ballRadius * 0.24, 0.0);

  symbol.moveTo(-ballRadius * 0.17, ballRadius * 0.07);
  symbol.lineTo(0.0, -ballRadius * 0.03);
  symbol.lineTo(ballRadius * 0.17, ballRadius * 0.07);

  painter.setBrush(Qt::NoBrush);
  QPen outlinePen(kOutlineColor, std::max(2.0, ballRadius * 0.062));
  outlinePen.setJoinStyle(Qt::MiterJoin);
  painter.setPen(outlinePen);
  painter.drawPath(symbol);

  QPen symbolPen(kSymbolColor, std::max(1.0, ballRadius * 0.034));
  symbolPen.setJoinStyle(Qt::MiterJoin);
  painter.setPen(symbolPen);
  painter.drawPath(symbol);
}

void drawHeadingBox(QPainter& painter, const QFont& baseFont, double ballRadius,
                    const QString& headingText) {
  const QRectF box(-ballRadius * 0.30, ballRadius * 0.53, ballRadius * 0.60, ballRadius * 0.26);

  painter.setPen(QPen(QColor(226, 233, 242, 180), std::max(1.0, ballRadius * 0.012)));
  painter.setBrush(QColor(8, 11, 15, 205));
  painter.drawRoundedRect(box, ballRadius * 0.05, ballRadius * 0.05);

  painter.setFont(makeDialFont(baseFont, ballRadius * 0.2, true));
  painter.setPen(kPrimaryText);
  painter.drawText(box, Qt::AlignCenter, headingText);
}

void drawNoDataBall(QPainter& painter, const QFont& baseFont, double ballRadius) {
  painter.setPen(Qt::NoPen);
  painter.setBrush(kNoDataFill);
  painter.drawEllipse(QPointF(0.0, 0.0), ballRadius, ballRadius);

  painter.setFont(makeDialFont(baseFont, ballRadius * 0.13, true));
  painter.setPen(kMutedText);
  painter.drawText(QRectF(-ballRadius, -ballRadius * 0.2, ballRadius * 2.0, ballRadius * 0.4),
                   Qt::AlignCenter, "NO ATTITUDE DATA");
}

// Painted with the host palette so the numbers stay legible whether the app
// is running a light or a dark theme.
void drawReadouts(QPainter& painter, const QFont& baseFont, const QPalette& palette,
                  const QRectF& stripRect, const std::optional<double>& rollDeg,
                  const std::optional<double>& pitchDeg, const std::optional<double>& yawDeg) {
  struct Readout {
    const char* label;
    QString value;
  };

  const Readout readouts[] = {{"ROLL", formatAngle(rollDeg)},
                              {"PITCH", formatAngle(pitchDeg)},
                              {"YAW", formatAngle(yawDeg)}};

  const QColor valueColor = palette.color(QPalette::WindowText);
  const QColor labelColor = palette.color(QPalette::Disabled, QPalette::WindowText);
  const QColor dividerColor(labelColor.red(), labelColor.green(), labelColor.blue(), 110);

  const double cellWidth = stripRect.width() / 3.0;
  const double labelPixels = stripRect.height() * 0.36;
  const double valuePixels = stripRect.height() * 0.46;

  for (int cell = 0; cell < 3; ++cell) {
    const QRectF cellRect(stripRect.left() + cell * cellWidth, stripRect.top(), cellWidth,
                          stripRect.height());
    const QRectF paddedRect =
        cellRect.adjusted(stripRect.height() * 0.22, 0.0, -stripRect.height() * 0.22, 0.0);

    if (cell > 0) {
      painter.setPen(QPen(dividerColor, 1.0));
      painter.drawLine(QPointF(cellRect.left(), cellRect.top() + stripRect.height() * 0.25),
                       QPointF(cellRect.left(), cellRect.bottom() - stripRect.height() * 0.25));
    }

    // Shrink the pair together when label and value would otherwise run into each other.
    QFont labelFont = makeDialFont(baseFont, labelPixels, true);
    QFont valueFont = makeDialFont(baseFont, valuePixels, true);
    const double needed = QFontMetricsF(labelFont).horizontalAdvance(readouts[cell].label) +
                          QFontMetricsF(valueFont).horizontalAdvance(readouts[cell].value) +
                          stripRect.height() * 0.2;
    if (needed > paddedRect.width()) {
      const double scale = paddedRect.width() / needed;
      labelFont = makeDialFont(baseFont, labelPixels * scale, true);
      valueFont = makeDialFont(baseFont, valuePixels * scale, true);
    }

    painter.setFont(labelFont);
    painter.setPen(labelColor);
    painter.drawText(paddedRect, Qt::AlignLeft | Qt::AlignVCenter, readouts[cell].label);

    painter.setFont(valueFont);
    painter.setPen(valueColor);
    painter.drawText(paddedRect, Qt::AlignRight | Qt::AlignVCenter, readouts[cell].value);
  }
}

} // namespace

AttitudeIndicator::AttitudeIndicator(QWidget* parent) : QWidget(parent) {
  QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  policy.setHeightForWidth(true);
  setSizePolicy(policy);

  animationTimer_ = new QTimer(this);
  animationTimer_->setInterval(kAnimationIntervalMs);
  connect(animationTimer_, &QTimer::timeout, this, &AttitudeIndicator::stepAnimation);
}

void AttitudeIndicator::setAttitude(std::optional<double> rollDeg, std::optional<double> pitchDeg,
                                    std::optional<double> yawDeg) {
  const bool hadAttitude = hasAttitude();

  rollDeg_ = finiteOrNullopt(rollDeg);
  pitchDeg_ = finiteOrNullopt(pitchDeg);
  yawDeg_ = finiteOrNullopt(yawDeg);

  startAnimation(!hadAttitude);
}

void AttitudeIndicator::clearAttitude() {
  rollDeg_.reset();
  pitchDeg_.reset();
  yawDeg_.reset();

  startAnimation(true);
}

bool AttitudeIndicator::hasAttitude() const {
  return rollDeg_.has_value() || pitchDeg_.has_value() || yawDeg_.has_value();
}

std::optional<double> AttitudeIndicator::rollDeg() const {
  return rollDeg_;
}

std::optional<double> AttitudeIndicator::pitchDeg() const {
  return pitchDeg_;
}

std::optional<double> AttitudeIndicator::yawDeg() const {
  return yawDeg_;
}

QSize AttitudeIndicator::sizeHint() const {
  return QSize(280, 318);
}

QSize AttitudeIndicator::minimumSizeHint() const {
  return QSize(180, 208);
}

bool AttitudeIndicator::hasHeightForWidth() const {
  return true;
}

int AttitudeIndicator::heightForWidth(int width) const {
  const double side = std::clamp(static_cast<double>(width), 0.0, kMaximumDialSide);
  const double stripHeight = std::clamp(side * 0.14, 22.0, 38.0);
  return static_cast<int>(std::round(side + stripHeight));
}

void AttitudeIndicator::startAnimation(bool snapToTarget) {
  if (snapToTarget) {
    animationTimer_->stop();
    displayedRollDeg_ = rollDeg_.value_or(0.0);
    displayedPitchDeg_ = pitchDeg_.value_or(0.0);
    displayedYawDeg_ = normalizeDegrees(yawDeg_.value_or(0.0));
    update();
    return;
  }

  if (!animationTimer_->isActive()) {
    animationTimer_->start();
  }
}

void AttitudeIndicator::stepAnimation() {
  bool settled = true;

  const auto ease = [&settled](double current, double target, bool wraps) {
    const double delta = wraps ? shortestAngularDelta(current, target) : target - current;
    if (std::abs(delta) < kAnimationSettledDeg) {
      return target;
    }

    settled = false;
    const double next = current + delta * kAnimationSmoothing;
    return wraps ? normalizeDegrees(next) : next;
  };

  displayedRollDeg_ = ease(displayedRollDeg_, rollDeg_.value_or(0.0), true);
  displayedPitchDeg_ = ease(displayedPitchDeg_, pitchDeg_.value_or(0.0), false);
  displayedYawDeg_ = ease(displayedYawDeg_, normalizeDegrees(yawDeg_.value_or(0.0)), true);

  if (settled) {
    animationTimer_->stop();
  }

  update();
}

void AttitudeIndicator::paintEvent(QPaintEvent* /*event*/) {
  const double widgetWidth = width();
  const double widgetHeight = height();

  double stripHeight = std::clamp(std::min(widgetWidth, widgetHeight) * 0.14, 22.0, 38.0);
  double dialSide = std::min(widgetWidth, widgetHeight - stripHeight);
  if (dialSide < 80.0) {
    stripHeight = 0.0;
    dialSide = std::min(widgetWidth, widgetHeight);
  }
  if (dialSide <= 0.0) {
    return;
  }

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);

  const QRectF dialRect((widgetWidth - dialSide) / 2.0,
                        std::max(0.0, (widgetHeight - stripHeight - dialSide) / 2.0), dialSide,
                        dialSide);
  const double radius = dialSide / 2.0 - 1.0;
  const double ballRadius = radius * 0.76;
  const QFont baseFont = font();
  const bool dataAvailable = hasAttitude();

  painter.save();
  painter.translate(dialRect.center());

  drawCompassCard(painter, baseFont, radius, displayedYawDeg_, dataAvailable);

  if (dataAvailable) {
    drawAttitudeBall(painter, baseFont, ballRadius, displayedRollDeg_, displayedPitchDeg_);
    drawRollScale(painter, ballRadius, displayedRollDeg_);
    drawRollPointer(painter, ballRadius);
    drawAircraftSymbol(painter, ballRadius);
    drawHeadingBox(painter, baseFont, ballRadius, formatHeading(yawDeg_));
  } else {
    drawNoDataBall(painter, baseFont, ballRadius);
  }

  painter.restore();

  if (stripHeight > 0.0) {
    const double visibleStripHeight = std::min(stripHeight, widgetHeight - dialRect.bottom());
    if (visibleStripHeight > 0.0) {
      drawReadouts(painter, baseFont, palette(),
                   QRectF(0.0, dialRect.bottom(), widgetWidth, visibleStripHeight), rollDeg_,
                   pitchDeg_, yawDeg_);
    }
  }
}

} // namespace e2c::ui::widgets
