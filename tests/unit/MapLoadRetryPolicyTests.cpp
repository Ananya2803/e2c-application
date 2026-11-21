#include "ui/widgets/MapLoadRetryPolicy.h"

#include <QtTest>

using e2c::ui::widgets::MapLoadRetryPolicy;

class MapLoadRetryPolicyTests : public QObject {
  Q_OBJECT

private slots:
  void delaysDoubleFromInitialValue() {
    MapLoadRetryPolicy policy;
    QCOMPARE(policy.nextDelayMs(), 2000);
    QCOMPARE(policy.nextDelayMs(), 4000);
    QCOMPARE(policy.nextDelayMs(), 8000);
    QCOMPARE(policy.nextDelayMs(), 16000);
    QCOMPARE(policy.attempts(), 4);
  }

  void delayIsCappedAndKeepsRetrying() {
    MapLoadRetryPolicy policy;
    int last = 0;
    for (int i = 0; i < 20; ++i) {
      last = policy.nextDelayMs();
      QVERIFY(last <= MapLoadRetryPolicy::kMaxDelayMs);
    }
    QCOMPARE(last, MapLoadRetryPolicy::kMaxDelayMs);
    QCOMPARE(policy.nextDelayMs(), MapLoadRetryPolicy::kMaxDelayMs);
  }

  void resetRestartsSequence() {
    MapLoadRetryPolicy policy;
    policy.nextDelayMs();
    policy.nextDelayMs();
    policy.nextDelayMs();
    policy.reset();
    QCOMPARE(policy.attempts(), 0);
    QCOMPARE(policy.nextDelayMs(), MapLoadRetryPolicy::kInitialDelayMs);
  }
};

QTEST_APPLESS_MAIN(MapLoadRetryPolicyTests)
#include "MapLoadRetryPolicyTests.moc"
