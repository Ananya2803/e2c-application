#pragma once

#include <optional>
#include <QSize>
#include <QWidget>

class QPaintEvent;
class QTimer;

namespace e2c::ui::widgets {

// Artificial-horizon instrument: a roll/pitch attitude ball wrapped in a
// rotating yaw compass card, with the exact angles printed underneath.
class AttitudeIndicator : public QWidget {
  Q_OBJECT

public:
  explicit AttitudeIndicator(QWidget* parent = nullptr);

  void setAttitude(std::optional<double> rollDeg, std::optional<double> pitchDeg,
                   std::optional<double> yawDeg);
  void clearAttitude();

  bool hasAttitude() const;
  std::optional<double> rollDeg() const;
  std::optional<double> pitchDeg() const;
  std::optional<double> yawDeg() const;

  QSize sizeHint() const override;
  QSize minimumSizeHint() const override;
  bool hasHeightForWidth() const override;
  int heightForWidth(int width) const override;

protected:
  void paintEvent(QPaintEvent* event) override;

private:
  void startAnimation(bool snapToTarget);
  void stepAnimation();

  std::optional<double> rollDeg_;
  std::optional<double> pitchDeg_;
  std::optional<double> yawDeg_;

  // Values actually painted; they ease toward the telemetry values so the
  // 2 Hz refresh does not look like a stutter.
  double displayedRollDeg_ = 0.0;
  double displayedPitchDeg_ = 0.0;
  double displayedYawDeg_ = 0.0;

  QTimer* animationTimer_ = nullptr;
};

} // namespace e2c::ui::widgets
