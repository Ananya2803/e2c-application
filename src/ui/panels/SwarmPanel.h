#pragma once

#include "domain/swarm/Boids.h"

#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;
class QWidget;

namespace e2c::ui::panels {

struct SwarmGroupView {
  domain::swarm::SwarmDefinition definition;
  domain::swarm::SwarmRunState state = domain::swarm::SwarmRunState::Ready;
  QString status;
  QString error;
  QStringList memberLabels;
};

class SwarmPanel : public QWidget {
  Q_OBJECT

public:
  explicit SwarmPanel(QWidget* parent = nullptr);

  void setGroups(const std::vector<SwarmGroupView>& groups);
  QString selectedGroupId() const;
  std::optional<double> commonRelativeAltitudeMeters() const;

signals:
  void createRequested();
  void deleteRequested(const QString& groupId);
  void setDestinationRequested(const QString& groupId,
                               std::optional<double> commonRelativeAltitudeMeters);
  void startRequested(const QString& groupId, double separationMeters,
                      double maximumSpeedMetersPerSecond,
                      std::optional<double> commonRelativeAltitudeMeters);
  void armRequested(const QString& groupId);
  void takeoffRequested(const QString& groupId, double commonRelativeAltitudeMeters);
  void landRequested(const QString& groupId);
  void disarmRequested(const QString& groupId);
  void returnToLaunchRequested(const QString& groupId);
  void stopRequested(const QString& groupId);
  void retryHoldRequested(const QString& groupId);

private:
  void refreshSelectedGroup();
  void updateButtons();

  std::vector<SwarmGroupView> groups_;
  QComboBox* groupCombo_ = nullptr;
  QLabel* stateLabel_ = nullptr;
  QLabel* statusLabel_ = nullptr;
  QLabel* destinationLabel_ = nullptr;
  QLabel* errorLabel_ = nullptr;
  QListWidget* memberList_ = nullptr;
  QDoubleSpinBox* separationSpin_ = nullptr;
  QDoubleSpinBox* maximumSpeedSpin_ = nullptr;
  QWidget* altitudeRow_ = nullptr;
  QDoubleSpinBox* relativeAltitudeSpin_ = nullptr;
  QPushButton* deleteButton_ = nullptr;
  QPushButton* destinationButton_ = nullptr;
  QPushButton* startButton_ = nullptr;
  QPushButton* armButton_ = nullptr;
  QPushButton* takeoffButton_ = nullptr;
  QPushButton* landButton_ = nullptr;
  QPushButton* disarmButton_ = nullptr;
  QPushButton* returnToLaunchButton_ = nullptr;
  QPushButton* stopButton_ = nullptr;
  QPushButton* retryHoldButton_ = nullptr;
  QString loadedGroupId_;
  std::optional<double> loadedSeparationMeters_;
  std::optional<double> loadedMaximumSpeedMetersPerSecond_;
  std::optional<double> loadedRelativeAltitudeMeters_;
};

} // namespace e2c::ui::panels
