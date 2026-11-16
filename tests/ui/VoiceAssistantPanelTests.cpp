#include "ui/panels/VoiceAssistantPanel.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QToolButton>
#include <QtTest/QtTest>

using e2c::application::voice::VoiceSessionState;
using e2c::ui::panels::VoiceAssistantPanel;

class VoiceAssistantPanelTests : public QObject {
  Q_OBJECT

private slots:
  void typedCommandEmitsSignalAndClearsInput();
  void emptyTypedCommandIsIgnored();
  void confirmationCardEmitsConfirm();
  void confirmationCardEmitsRejectAndDisablesButtons();
  void sessionStateUpdatesLabel();
  void playbackButtonEnablesAndEmits();
};

void VoiceAssistantPanelTests::typedCommandEmitsSignalAndClearsInput() {
  VoiceAssistantPanel panel;
  QSignalSpy submittedSpy(&panel, &VoiceAssistantPanel::textCommandSubmitted);
  auto* input = panel.findChild<QLineEdit*>("voiceCommandInput");
  QVERIFY(input != nullptr);

  input->setText("arm falcon one");
  QTest::keyClick(input, Qt::Key_Return);

  QCOMPARE(submittedSpy.count(), 1);
  QCOMPARE(submittedSpy.first().first().toString(), QString("arm falcon one"));
  QVERIFY(input->text().isEmpty());
}

void VoiceAssistantPanelTests::emptyTypedCommandIsIgnored() {
  VoiceAssistantPanel panel;
  QSignalSpy submittedSpy(&panel, &VoiceAssistantPanel::textCommandSubmitted);
  auto* input = panel.findChild<QLineEdit*>("voiceCommandInput");
  QVERIFY(input != nullptr);

  input->setText("   ");
  QTest::keyClick(input, Qt::Key_Return);

  QCOMPARE(submittedSpy.count(), 0);
}

void VoiceAssistantPanelTests::confirmationCardEmitsConfirm() {
  VoiceAssistantPanel panel;
  QSignalSpy confirmSpy(&panel, &VoiceAssistantPanel::confirmRequested);

  panel.showConfirmation("call-1", "ARM FALCON-1");
  auto* confirmButton = panel.findChild<QPushButton*>("voiceConfirmButton");
  QVERIFY(confirmButton != nullptr);
  confirmButton->click();

  QCOMPARE(confirmSpy.count(), 1);
  QCOMPARE(confirmSpy.first().first().toString(), QString("call-1"));
}

void VoiceAssistantPanelTests::confirmationCardEmitsRejectAndDisablesButtons() {
  VoiceAssistantPanel panel;
  QSignalSpy rejectSpy(&panel, &VoiceAssistantPanel::rejectRequested);

  panel.showConfirmation("call-2", "TAKEOFF FALCON-1 to 25 m");
  auto* rejectButton = panel.findChild<QPushButton*>("voiceRejectButton");
  auto* confirmButton = panel.findChild<QPushButton*>("voiceConfirmButton");
  QVERIFY(rejectButton != nullptr);
  QVERIFY(confirmButton != nullptr);
  rejectButton->click();

  QCOMPARE(rejectSpy.count(), 1);
  QCOMPARE(rejectSpy.first().first().toString(), QString("call-2"));
  QVERIFY(!rejectButton->isEnabled());
  QVERIFY(!confirmButton->isEnabled());
}

void VoiceAssistantPanelTests::sessionStateUpdatesLabel() {
  VoiceAssistantPanel panel;
  auto* stateLabel = panel.findChild<QLabel*>("voiceStateLabel");
  QVERIFY(stateLabel != nullptr);
  QCOMPARE(stateLabel->text(), QString("Ready"));

  panel.setSessionState(VoiceSessionState::Recording);
  QVERIFY(stateLabel->text().contains("Recording"));

  panel.setSessionState(VoiceSessionState::AwaitingConfirmation);
  QVERIFY(stateLabel->text().contains("confirmation"));

  panel.setSessionState(VoiceSessionState::Idle);
  QCOMPARE(stateLabel->text(), QString("Ready"));
}

void VoiceAssistantPanelTests::playbackButtonEnablesAndEmits() {
  VoiceAssistantPanel panel;
  QSignalSpy playbackSpy(&panel, &VoiceAssistantPanel::playbackRequested);
  auto* playbackButton = panel.findChild<QToolButton*>("voicePlaybackButton");
  QVERIFY(playbackButton != nullptr);
  QVERIFY(!playbackButton->isEnabled()); // nothing recorded yet

  panel.setPlaybackAvailable(true);
  QVERIFY(playbackButton->isEnabled());
  playbackButton->click();

  QCOMPARE(playbackSpy.count(), 1);
}

QTEST_MAIN(VoiceAssistantPanelTests)
#include "VoiceAssistantPanelTests.moc"
