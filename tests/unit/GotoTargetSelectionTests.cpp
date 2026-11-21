#include "ui/helpers/GotoTargetSelection.h"

#include <QtTest/QtTest>

#include <optional>

namespace {

using e2c::domain::navigation::GeoPoint;
using e2c::ui::helpers::ManualGotoTargetResolution;
using e2c::ui::helpers::PlottedGotoTargetChoice;
using e2c::ui::helpers::resolveManualGotoTarget;

const GeoPoint kPlottedTarget{12.971599, 77.594566, 0.0};

} // namespace

class GotoTargetSelectionTests : public QObject {
  Q_OBJECT

private slots:
  void withoutPlottedTargetStartsFreshPickWithoutAsking();
  void plottedTargetIsNeverDispatchedWithoutAsking();
  void plottedTargetIsDispatchedOnlyWhenConfirmed();
  void pickNewTargetDoesNotDispatchPlottedTarget();
  void cancelAbortsGoto();
  void missingConfirmationFallsBackToFreshPick();
};

void GotoTargetSelectionTests::withoutPlottedTargetStartsFreshPickWithoutAsking() {
  int promptCount = 0;
  const auto resolution = resolveManualGotoTarget(std::nullopt, [&](const GeoPoint&) {
    ++promptCount;
    return PlottedGotoTargetChoice::GoToPlottedTarget;
  });

  QCOMPARE(promptCount, 0);
  QCOMPARE(resolution.action, ManualGotoTargetResolution::Action::PickTargetOnMap);
  QVERIFY(!resolution.target.has_value());
}

void GotoTargetSelectionTests::plottedTargetIsNeverDispatchedWithoutAsking() {
  // Regression for #130: a previously plotted point used to be dispatched
  // straight away. The operator must now be shown that exact point first.
  int promptCount = 0;
  std::optional<GeoPoint> promptedTarget;
  resolveManualGotoTarget(kPlottedTarget, [&](const GeoPoint& target) {
    ++promptCount;
    promptedTarget = target;
    return PlottedGotoTargetChoice::PickNewTarget;
  });

  QCOMPARE(promptCount, 1);
  QVERIFY(promptedTarget.has_value());
  QCOMPARE(promptedTarget->latitude, kPlottedTarget.latitude);
  QCOMPARE(promptedTarget->longitude, kPlottedTarget.longitude);
}

void GotoTargetSelectionTests::plottedTargetIsDispatchedOnlyWhenConfirmed() {
  const auto resolution = resolveManualGotoTarget(
      kPlottedTarget, [](const GeoPoint&) { return PlottedGotoTargetChoice::GoToPlottedTarget; });

  QCOMPARE(resolution.action, ManualGotoTargetResolution::Action::Dispatch);
  QVERIFY(resolution.target.has_value());
  QCOMPARE(resolution.target->latitude, kPlottedTarget.latitude);
  QCOMPARE(resolution.target->longitude, kPlottedTarget.longitude);
}

void GotoTargetSelectionTests::pickNewTargetDoesNotDispatchPlottedTarget() {
  const auto resolution = resolveManualGotoTarget(
      kPlottedTarget, [](const GeoPoint&) { return PlottedGotoTargetChoice::PickNewTarget; });

  QCOMPARE(resolution.action, ManualGotoTargetResolution::Action::PickTargetOnMap);
  QVERIFY(!resolution.target.has_value());
}

void GotoTargetSelectionTests::cancelAbortsGoto() {
  const auto resolution = resolveManualGotoTarget(
      kPlottedTarget, [](const GeoPoint&) { return PlottedGotoTargetChoice::Cancel; });

  QCOMPARE(resolution.action, ManualGotoTargetResolution::Action::Abort);
  QVERIFY(!resolution.target.has_value());
}

void GotoTargetSelectionTests::missingConfirmationFallsBackToFreshPick() {
  const auto resolution = resolveManualGotoTarget(kPlottedTarget, {});

  QCOMPARE(resolution.action, ManualGotoTargetResolution::Action::PickTargetOnMap);
  QVERIFY(!resolution.target.has_value());
}

QTEST_MAIN(GotoTargetSelectionTests)
#include "GotoTargetSelectionTests.moc"
