#include "application/fleet/FleetService.h"
#include "domain/assets/AssetTypes.h"
#include "ui/dialogs/AddAssetDialog.h"
#include "ui/dialogs/CreateSwarmDialog.h"
#include "ui/helpers/AssetDisplay.h"
#include "ui/main_window/MainWindow.h"
#include "ui/models/FleetListModel.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/ControlPanel.h"
#include "ui/panels/MissionSidebar.h"
#include "ui/panels/RightSidebar.h"
#include "ui/panels/SwarmPanel.h"
#include "ui/panels/TelemetryPanel.h"
#include "ui/panels/VideoWorkspacePanel.h"
#include "ui/shell/StatusStripWidget.h"
#include "ui/shell/TopBarWidget.h"
#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/ActionButtonGroup.h"

#include <limits>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTimer>
#include <QtTest/QtTest>

#include <limits>

namespace {

std::vector<e2c::ui::models::AssetLink> buildDefaultAssets() {
  return {{"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550, "uav-varuna"},
          {"AFIB-01", "usv", 5, "TCP", "192.168.10.50", 5760, "afib-01"},
          {"AUV-BEL-01", "uuv", 6, "Serial", "COM3", 115200, "auv-bel-01"}};
}

std::vector<e2c::ui::models::AssetLink>
buildAssetsById(std::initializer_list<const char*> assetIds) {
  auto assets = buildDefaultAssets();
  assets.erase(std::remove_if(assets.begin(), assets.end(),
                              [&assetIds](const e2c::ui::models::AssetLink& asset) {
                                return std::none_of(
                                    assetIds.begin(), assetIds.end(),
                                    [&asset](const char* assetId) { return asset.id == assetId; });
                              }),
               assets.end());
  return assets;
}

// A roster wired to its own fleet, the way MainWindow wires it.
struct RosterFixture {
  e2c::application::fleet::FleetService service;
  e2c::ui::models::FleetListModel model{&service};
  QItemSelectionModel selection{&model};
  e2c::ui::panels::AssetRosterPanel roster;

  explicit RosterFixture(const std::vector<e2c::ui::models::AssetLink>& assets = {}) {
    roster.setFleetModel(&model, &selection);
    // The roster lists newest first and selects each added asset, so adding in reverse leaves the
    // assets in their given order with the first one selected.
    for (auto it = assets.rbegin(); it != assets.rend(); ++it) {
      service.addAsset(*it);
    }
  }

  QListView* list() const {
    return roster.findChild<QListView*>("assetRosterList");
  }
};

// The roster rows the filter leaves visible, top to bottom.
QStringList visibleRosterRows(const QListView* list) {
  QStringList rows;
  if (list->model() == nullptr) {
    return rows;
  }
  for (int row = 0; row < list->model()->rowCount(); ++row) {
    if (!list->isRowHidden(row)) {
      rows.append(list->model()->index(row, 0).data().toString());
    }
  }
  return rows;
}

e2c::ui::panels::MissionLibraryEntry makeNewTacticalRouteTemplate() {
  return {"new-tactical-route",
          "New Tactical Route",
          "uav",
          "UAV",
          "3 waypoints",
          "Low-friction patrol draft for the current aerial asset package."};
}

// Clicks the dialog's Connect button and closes any warning box accept() raises. Returns the
// warning's text, or an empty string when no warning was shown. The title is not captured:
// QMessageBox ignores window titles on macOS, so assertions must key off the message text.
QString clickConnectAndCaptureWarning(QDialogButtonBox* buttonBox) {
  QString warning;
  QTimer closer;
  closer.setInterval(10);
  QObject::connect(&closer, &QTimer::timeout, [&warning]() {
    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
      warning = box->text();
      box->close();
    }
  });
  closer.start();
  buttonBox->button(QDialogButtonBox::Ok)->click();
  closer.stop();
  return warning;
}

} // namespace

class ShellWidgetTests : public QObject {
  Q_OBJECT

private slots:
  void topBarShowsViewsAndClock();
  void statusStripShowsShellStatus();
  void statusStripTonesHealthIndicator();
  void topBarMarksVoiceStateForTheme();
  void topBarTonesLinkPillAndHostsSettingsMenu();
  void controlPanelShowsOnePromptWithoutSelection();
  void commandButtonsMeetTouchTarget();
  void mainWindowThemeMenuAppliesAndSavesTheme();
  void mainWindowInitializesStatusStripFromLinkState();
  void assetRosterListsSeedAssets();
  void assetRosterShowsActiveFilter();
  void assetRosterFiltersByType();
  void assetRosterPrependsAndSelectsAddedAsset();
  void assetRosterEmitsAddAssetRequested();
  void assetRosterUpdatesSelectedAssetVideoFeed();
  void assetRosterUpdatesSelectedVehicle();
  void assetRosterClickingSelectedAssetTogglesSelectionOff();
  void assetRosterSelectsNeighbourOfRemovedAsset();
  void assetRosterClearsSelectionFilteredOutOfView();
  void addAssetDialogShowsDefaultConnectionForm();
  void addAssetDialogRequiresTargetForNetworkLinks();
  void addAssetDialogRejectsPortsAssignedToOtherAssets();
  void addAssetDialogAssignsNextAvailableSysId();
  void addAssetDialogOffersManagedPlatformsByAssetType();
  void addAssetDialogAllocatesUniqueManagedUdpPort();
  void addAssetDialogRequiresSerialDeviceForManagedServer();
  void addAssetDialogDoesNotOfferUnsupportedUuv();
  void addAssetDialogKeepsUserEditedPortWhenLinkTypeChanges();
  void addAssetDialogRejectsManagedServerForAssetTypeWithoutCommandBackend();
  void addAssetDialogAcceptsAssetTypesWithCommandBackend();
  void addAssetDialogFitsScreensShorterThanItsForm();
  void createSwarmDialogEnforcesHomogeneousSelection();
  void controlPanelUpdatesCommandsByVehicleType();
  void controlPanelLocksIndividualCommandsForActiveSwarm();
  void topBarEmitsVideoViewSelection();
  void mainWindowSwitchesToVideoWorkspace();
  void mainWindowSwitchesToMissionWorkspace();
  void missionSidebarShowsMissionLibraryPlaceholders();
  void missionSidebarOpensTemplateEditorAndTracksWaypoints();
  void missionSidebarRejectsInvalidWaypointCoordinates();
  void missionSidebarKeepsSelectedWaypointWhileEditing();
  void videoWorkspaceShowsMultiStreamPlaceholders();
  void telemetryPanelShowsTelemetryPlaceholders();
  void telemetryPanelShowsSelectedAssetVideoFeedControls();
  void telemetryPanelDisplaysLiveTelemetryValues();
  void telemetryPanelShowsPlaceholderForNonFiniteValues();
  void rightSidebarShowsControlAndTelemetryTabs();
  void swarmPanelDisplaysGroupAndSafeControls();
  void swarmPanelPreservesFocusedConfigurationEdits();
};

void ShellWidgetTests::topBarShowsViewsAndClock() {
  e2c::ui::shell::TopBarWidget widget;

  auto* tabBar = widget.findChild<QTabBar*>();
  QVERIFY(tabBar != nullptr);
#ifdef E2C_ENABLE_SENSOR_VIEW
  QCOMPARE(tabBar->count(), 5);
  QCOMPARE(tabBar->tabText(2), QString("Sensor View"));
#else
  QCOMPARE(tabBar->count(), 4);
#endif
  QCOMPARE(tabBar->tabText(0), QString("Fly View"));
  QCOMPARE(tabBar->tabText(tabBar->count() - 1), QString("Replay View"));

  const QRegularExpression clockPattern("^\\d{2}:\\d{2}:\\d{2}$");
  bool foundClockLabel = false;

  for (auto* label : widget.findChildren<QLabel*>()) {
    if (clockPattern.match(label->text()).hasMatch()) {
      foundClockLabel = true;
      break;
    }
  }

  QVERIFY(foundClockLabel);
}

void ShellWidgetTests::statusStripTonesHealthIndicator() {
  e2c::ui::shell::StatusStripWidget widget;
  QLabel* indicator = nullptr;
  for (auto* label : widget.findChildren<QLabel*>()) {
    if (label->text() == QString::fromUtf8("•")) {
      indicator = label;
    }
  }
  QVERIFY(indicator != nullptr);
  const char* tone = e2c::ui::theme::kTonePropertyName;
  QCOMPARE(indicator->property(tone).toString(), QString("offline"));

  widget.setHealthState(e2c::ui::shell::StatusStripWidget::HealthState::Degraded);
  QCOMPARE(indicator->property(tone).toString(), QString("caution"));
  widget.setHealthState(e2c::ui::shell::StatusStripWidget::HealthState::Nominal);
  QCOMPARE(indicator->property(tone).toString(), QString("nominal"));
  QVERIFY(indicator->styleSheet().isEmpty());
}

void ShellWidgetTests::topBarMarksVoiceStateForTheme() {
  using e2c::application::voice::VoiceSessionState;
  e2c::ui::shell::TopBarWidget topBar;
  auto* mic = topBar.findChild<QToolButton*>("voiceMicButton");
  QVERIFY(mic != nullptr);
  QVERIFY(!mic->property("voiceState").isValid());

  topBar.setVoiceState(VoiceSessionState::Recording);
  QCOMPARE(mic->property("voiceState").toString(), QString("recording"));
  topBar.setVoiceState(VoiceSessionState::Thinking);
  QCOMPARE(mic->property("voiceState").toString(), QString("busy"));
  topBar.setVoiceState(VoiceSessionState::AwaitingConfirmation);
  QCOMPARE(mic->property("voiceState").toString(), QString("confirm"));
  topBar.setVoiceState(VoiceSessionState::Error);
  QCOMPARE(mic->property("voiceState").toString(), QString("error"));
  topBar.setVoiceState(VoiceSessionState::Idle);
  QVERIFY(!mic->property("voiceState").isValid());
  QVERIFY(mic->styleSheet().isEmpty());
}

void ShellWidgetTests::topBarTonesLinkPillAndHostsSettingsMenu() {
  e2c::ui::shell::TopBarWidget topBar;
  auto* link = topBar.findChild<QLabel*>("topBarLinkStatus");
  QVERIFY(link != nullptr);
  const char* tone = e2c::ui::theme::kTonePropertyName;
  QCOMPARE(link->property(tone).toString(), QString("offline"));

  topBar.setLinkStatus("1 link connected", true);
  QCOMPARE(link->text(), QString("Link: 1 link connected"));
  QCOMPARE(link->property(tone).toString(), QString("nominal"));
  topBar.setLinkStatus("disconnected", false);
  QCOMPARE(link->property(tone).toString(), QString("offline"));

  QVERIFY(topBar.findChild<QToolButton*>("topBarSettingsButton") == nullptr);
  QMenu menu;
  topBar.setSettingsMenu(&menu);
  auto* settings = topBar.findChild<QToolButton*>("topBarSettingsButton");
  QVERIFY(settings != nullptr);
  QCOMPARE(settings->menu(), &menu);
}

void ShellWidgetTests::controlPanelShowsOnePromptWithoutSelection() {
  e2c::ui::panels::ControlPanel widget;
  auto* prompt = widget.findChild<QLabel*>("controlPanelNoSelection");
  auto* masterArm = widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("masterArmActions");
  QVERIFY(prompt != nullptr);
  QVERIFY(masterArm != nullptr);
  widget.show();

  QVERIFY(prompt->isVisible());
  QVERIFY(!masterArm->isVisible());

  widget.setSelectedAsset({"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550});
  QVERIFY(!prompt->isVisible());
  QVERIFY(masterArm->isVisible());

  widget.clearSelectedAsset();
  QVERIFY(prompt->isVisible());
  QVERIFY(!masterArm->isVisible());
}

void ShellWidgetTests::commandButtonsMeetTouchTarget() {
  e2c::ui::panels::SwarmPanel swarmPanel;
  for (const char* name :
       {"armSwarmButton", "takeoffSwarmButton", "landSwarmButton", "disarmSwarmButton",
        "startSwarmButton", "returnSwarmButton", "stopSwarmButton", "retrySwarmHoldButton"}) {
    auto* button = swarmPanel.findChild<QPushButton*>(name);
    QVERIFY2(button != nullptr, name);
    QVERIFY2(button->minimumHeight() >= e2c::ui::theme::kCommandButtonMinHeight, name);
  }

  e2c::ui::widgets::ActionButtonGroup group({{"arm", "Arm", true}}, 1);
  QVERIFY(group.button("arm")->minimumHeight() >= e2c::ui::theme::kCommandButtonMinHeight);
  QVERIFY(e2c::ui::theme::kCommandButtonMinHeight >= 40);
}

void ShellWidgetTests::mainWindowThemeMenuAppliesAndSavesTheme() {
  qputenv("E2C_DISABLE_WEBENGINE_IN_TESTS", "1");
  QTemporaryDir settingsDir;
  QVERIFY(settingsDir.isValid());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
  auto guard = qScopeGuard([]() {
    qunsetenv("E2C_DISABLE_WEBENGINE_IN_TESTS");
    QSettings::setDefaultFormat(QSettings::NativeFormat);
    e2c::ui::theme::applyTheme(e2c::ui::theme::ThemeId::System);
  });

  e2c::ui::theme::applyTheme(e2c::ui::theme::ThemeId::Dark);
  e2c::ui::main_window::MainWindow window;
  auto* dark = window.findChild<QAction*>("themeAction_dark");
  auto* day = window.findChild<QAction*>("themeAction_day");
  auto* system = window.findChild<QAction*>("themeAction_system");
  QVERIFY(dark != nullptr && day != nullptr && system != nullptr);
  QVERIFY(dark->isChecked());
  QVERIFY(!day->isChecked());

  day->trigger();
  QVERIFY(day->isChecked());
  QVERIFY(!dark->isChecked());
  QCOMPARE(e2c::ui::theme::currentTheme(), e2c::ui::theme::ThemeId::Day);
  QCOMPARE(window.palette().color(QPalette::Window), e2c::ui::theme::dayThemeTokens().background);
  QCOMPARE(e2c::ui::theme::loadThemePreference(QSettings()), e2c::ui::theme::ThemeId::Day);

  system->trigger();
  QCOMPARE(e2c::ui::theme::currentTheme(), e2c::ui::theme::ThemeId::System);
  QCOMPARE(e2c::ui::theme::loadThemePreference(QSettings()), e2c::ui::theme::ThemeId::System);
}

void ShellWidgetTests::statusStripShowsShellStatus() {
  e2c::ui::shell::StatusStripWidget widget;

  QStringList texts;
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }

  QVERIFY(texts.contains("System offline"));
  QVERIFY(texts.contains("Assets: 0"));
  QVERIFY(texts.contains("System initialization complete"));
  QVERIFY(texts.contains("E2C shell"));

  widget.setAssetCount(2);
  widget.setHealthState(e2c::ui::shell::StatusStripWidget::HealthState::Degraded);
  widget.setStatusMessage("1 of 2 command links connected");
  texts.clear();
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }
  QVERIFY(texts.contains("Assets: 2"));
  QVERIFY(texts.contains("System degraded"));
  QVERIFY(texts.contains("1 of 2 command links connected"));

  widget.setHealthState(e2c::ui::shell::StatusStripWidget::HealthState::Nominal);
  widget.setStatusMessage("2 command links connected");
  texts.clear();
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }
  QVERIFY(texts.contains("System nominal"));
  QVERIFY(texts.contains("2 command links connected"));
}

void ShellWidgetTests::mainWindowInitializesStatusStripFromLinkState() {
  qputenv("E2C_DISABLE_WEBENGINE_IN_TESTS", "1");
  auto restoreEnv = qScopeGuard([] { qunsetenv("E2C_DISABLE_WEBENGINE_IN_TESTS"); });

  e2c::ui::main_window::MainWindow window;

  QStringList texts;
  for (auto* label : window.findChildren<QLabel*>()) {
    texts.append(label->text());
  }

  QVERIFY(texts.contains("System offline"));
  QVERIFY(texts.contains("No assets connected"));
  QVERIFY(!texts.contains("System nominal"));
}

void ShellWidgetTests::assetRosterListsSeedAssets() {
  e2c::ui::panels::AssetRosterPanel widget;
  const auto& assetTypes = e2c::domain::assets::assetTypeDefinitions();

  auto* assetList = widget.findChild<QListView*>("assetRosterList");
  auto* filterTabs = widget.findChild<QTabBar*>("assetFilterTabs");
  auto* emptyStateLabel = widget.findChild<QLabel*>("assetRosterEmptyStateLabel");
  QVERIFY(assetList != nullptr);
  QVERIFY(filterTabs != nullptr);
  QVERIFY(emptyStateLabel != nullptr);
  QCOMPARE(visibleRosterRows(assetList).size(), 0);
  QCOMPARE(emptyStateLabel->text(), QString("No assets connected yet. Add one to get started."));
  QVERIFY(!emptyStateLabel->isHidden());

  QStringList filterTexts;
  for (int index = 0; index < filterTabs->count(); ++index) {
    filterTexts.append(filterTabs->tabText(index));
  }

  QVERIFY(filterTexts.contains("All"));
  for (const auto& assetType : assetTypes) {
    QVERIFY(filterTexts.contains(QString::fromStdString(assetType.displayName)));
  }

  QStringList buttonTexts;
  for (auto* button : widget.findChildren<QPushButton*>()) {
    buttonTexts.append(button->text());
  }
  QVERIFY(buttonTexts.contains("Add New Asset"));
}

void ShellWidgetTests::assetRosterShowsActiveFilter() {
  e2c::ui::panels::AssetRosterPanel widget;

  auto* filterTabs = widget.findChild<QTabBar*>("assetFilterTabs");

  QVERIFY(filterTabs != nullptr);
  QCOMPARE(filterTabs->currentIndex(), 0);
  QCOMPARE(filterTabs->tabText(filterTabs->currentIndex()), QString("All"));

  filterTabs->setCurrentIndex(1);

  QCOMPARE(filterTabs->tabText(filterTabs->currentIndex()), QString("UAV"));
}

void ShellWidgetTests::assetRosterFiltersByType() {
  RosterFixture fixture(buildDefaultAssets());
  auto& widget = fixture.roster;

  auto* assetList = fixture.list();
  auto* filterTabs = widget.findChild<QTabBar*>("assetFilterTabs");

  QVERIFY(assetList != nullptr);
  QVERIFY(filterTabs != nullptr);

  filterTabs->setCurrentIndex(1);
  QCOMPARE(visibleRosterRows(assetList), QStringList{"UAV-VARUNA"});

  filterTabs->setCurrentIndex(2);
  QCOMPARE(visibleRosterRows(assetList), QStringList{"AFIB-01"});

  filterTabs->setCurrentIndex(0);
  QCOMPARE(visibleRosterRows(assetList).size(), 3);
}

void ShellWidgetTests::assetRosterPrependsAndSelectsAddedAsset() {
  RosterFixture fixture(buildAssetsById({"afib-01", "auv-bel-01"}));
  auto& widget = fixture.roster;

  auto* assetList = fixture.list();
  auto* filterTabs = widget.findChild<QTabBar*>("assetFilterTabs");

  QVERIFY(assetList != nullptr);
  QVERIFY(filterTabs != nullptr);

  filterTabs->setCurrentIndex(2);
  fixture.service.addAsset({"UAV-BRAVO-02", "uav", 7, "UDP", "10.0.0.42", 14551, "uav-bravo-02"});

  QCOMPARE(visibleRosterRows(assetList).size(), 3);
  QCOMPARE(filterTabs->currentIndex(), 0);
  QCOMPARE(visibleRosterRows(assetList).constFirst(), QString("UAV-BRAVO-02"));

  filterTabs->setCurrentIndex(1);
  QCOMPARE(visibleRosterRows(assetList), QStringList{"UAV-BRAVO-02"});

  const auto selectedAsset = widget.selectedAsset();
  QVERIFY(selectedAsset.has_value());
  QCOMPARE(selectedAsset->callsign, QString("UAV-BRAVO-02"));
}

void ShellWidgetTests::assetRosterEmitsAddAssetRequested() {
  e2c::ui::panels::AssetRosterPanel widget;
  QSignalSpy spy(&widget, &e2c::ui::panels::AssetRosterPanel::addAssetRequested);

  auto* addAssetButton = widget.findChild<QPushButton*>("addAssetButton");
  QVERIFY(addAssetButton != nullptr);

  addAssetButton->click();

  QCOMPARE(spy.count(), 1);
}

void ShellWidgetTests::assetRosterUpdatesSelectedAssetVideoFeed() {
  qRegisterMetaType<e2c::ui::models::AssetLink>();

  RosterFixture fixture(buildAssetsById({"uav-varuna"}));
  auto& widget = fixture.roster;

  auto* assetList = fixture.list();

  QVERIFY(assetList != nullptr);
  QVERIFY(widget.findChild<QPushButton*>("configureVideoStreamButton") == nullptr);

  QSignalSpy changedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetChanged);
  QVERIFY(
      fixture.service.updateVideoStream("uav-varuna", "srt://relay.example.com:9000?streamid=uav"));

  const auto selectedAsset = widget.selectedAsset();
  QVERIFY(selectedAsset.has_value());
  QCOMPARE(selectedAsset->videoStreamUrl, QString("srt://relay.example.com:9000?streamid=uav"));
  QCOMPARE(changedSpy.count(), 1);
  QCOMPARE(qvariant_cast<e2c::ui::models::AssetLink>(changedSpy.takeFirst().at(0)).videoStreamUrl,
           QString("srt://relay.example.com:9000?streamid=uav"));
  QVERIFY(assetList->model()
              ->index(0, 0)
              .data(Qt::ToolTipRole)
              .toString()
              .contains("srt://relay.example.com:9000?streamid=uav"));
}

void ShellWidgetTests::assetRosterUpdatesSelectedVehicle() {
  qRegisterMetaType<e2c::ui::models::AssetLink>();

  RosterFixture fixture(buildDefaultAssets());
  auto& assetRoster = fixture.roster;
  e2c::ui::panels::RightSidebar sidebar;
  QSignalSpy selectionSpy(&assetRoster, &e2c::ui::panels::AssetRosterPanel::selectedAssetChanged);

  QObject::connect(&assetRoster, &e2c::ui::panels::AssetRosterPanel::selectedAssetChanged, &sidebar,
                   &e2c::ui::panels::RightSidebar::setSelectedAsset);

  if (const auto selectedAsset = assetRoster.selectedAsset(); selectedAsset.has_value()) {
    sidebar.setSelectedAsset(*selectedAsset);
  }

  auto* assetList = fixture.list();
  auto* selectedVehicleLabel = sidebar.findChild<QLabel*>("selectedVehicleLabel");
  auto* selectedVehicleTypeLabel = sidebar.findChild<QLabel*>("selectedVehicleTypeLabel");

  QVERIFY(assetList != nullptr);
  QVERIFY(selectedVehicleLabel != nullptr);
  QVERIFY(selectedVehicleTypeLabel != nullptr);

  const auto initialSelection = assetRoster.selectedAsset();
  QVERIFY(initialSelection.has_value());
  QCOMPARE(selectedVehicleLabel->text(), QString("Vehicle: %1").arg(initialSelection->callsign));
  QCOMPARE(selectedVehicleTypeLabel->text(),
           QString("Type: %1")
               .arg(e2c::ui::helpers::assetTypeDisplayName(initialSelection->assetTypeId)));

  QModelIndex nextItem;
  for (int row = 0; row < assetList->model()->rowCount(); ++row) {
    const auto candidate = assetList->model()->index(row, 0);
    if (candidate.data().toString() != initialSelection->callsign) {
      nextItem = candidate;
      break;
    }
  }

  QVERIFY(nextItem.isValid());
  assetList->setCurrentIndex(nextItem);

  QCOMPARE(selectionSpy.count(), 1);
  const auto emittedAsset =
      qvariant_cast<e2c::ui::models::AssetLink>(selectionSpy.takeFirst().at(0));
  const auto updatedSelection = assetRoster.selectedAsset();
  QVERIFY(updatedSelection.has_value());
  QCOMPARE(updatedSelection->callsign, emittedAsset.callsign);
  QCOMPARE(updatedSelection->assetTypeId, emittedAsset.assetTypeId);
  QCOMPARE(selectedVehicleLabel->text(), QString("Vehicle: %1").arg(emittedAsset.callsign));
  QCOMPARE(
      selectedVehicleTypeLabel->text(),
      QString("Type: %1").arg(e2c::ui::helpers::assetTypeDisplayName(emittedAsset.assetTypeId)));
}

void ShellWidgetTests::assetRosterClickingSelectedAssetTogglesSelectionOff() {
  qRegisterMetaType<e2c::ui::models::AssetLink>();

  RosterFixture fixture(buildAssetsById({"uav-varuna", "afib-01"}));
  auto& widget = fixture.roster;
  widget.show();
  QVERIFY(QTest::qWaitForWindowExposed(&widget));
  auto* assetList = fixture.list();
  QVERIFY(assetList != nullptr);
  QVERIFY(assetList->currentIndex().isValid());

  QSignalSpy clearedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetCleared);
  QSignalSpy changedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetChanged);

  const QRect selectedItemRect = assetList->visualRect(assetList->currentIndex());
  QVERIFY(selectedItemRect.isValid());

  QTest::mouseClick(assetList->viewport(), Qt::LeftButton, Qt::NoModifier,
                    selectedItemRect.center());

  QCOMPARE(clearedSpy.count(), 1);
  QVERIFY(!widget.selectedAsset().has_value());
  QVERIFY(!assetList->currentIndex().isValid());
  QCOMPARE(changedSpy.count(), 0);

  const auto firstItem = assetList->model()->index(0, 0);
  QVERIFY(firstItem.isValid());

  const QRect firstItemRect = assetList->visualRect(firstItem);
  QVERIFY(firstItemRect.isValid());

  QTest::mouseClick(assetList->viewport(), Qt::LeftButton, Qt::NoModifier, firstItemRect.center());

  QCOMPARE(clearedSpy.count(), 1);
  QCOMPARE(changedSpy.count(), 1);
  const auto reselectedAsset =
      qvariant_cast<e2c::ui::models::AssetLink>(changedSpy.takeFirst().at(0));
  const auto selectedAsset = widget.selectedAsset();
  QVERIFY(selectedAsset.has_value());
  QCOMPARE(selectedAsset->id, reselectedAsset.id);
  QVERIFY(assetList->currentIndex().isValid());
}

void ShellWidgetTests::assetRosterSelectsNeighbourOfRemovedAsset() {
  qRegisterMetaType<e2c::ui::models::AssetLink>();

  RosterFixture fixture(buildDefaultAssets());
  auto& widget = fixture.roster;
  QSignalSpy clearedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetCleared);
  QSignalSpy changedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetChanged);
  QSignalSpy countSpy(&widget, &e2c::ui::panels::AssetRosterPanel::assetCountChanged);

  // Removing an unselected asset keeps the selection and reports no selection change.
  QCOMPARE(widget.selectedAsset()->id, QString("uav-varuna"));
  QVERIFY(fixture.service.removeAsset(buildAssetsById({"auv-bel-01"}).front()) != nullptr);
  QCOMPARE(widget.selectedAsset()->id, QString("uav-varuna"));
  QCOMPARE(changedSpy.count(), 0);
  QCOMPARE(countSpy.takeLast().at(0).toInt(), 2);

  // Removing the selected asset selects the one that took its place, with a single change signal.
  QVERIFY(fixture.service.removeAsset(buildAssetsById({"uav-varuna"}).front()) != nullptr);
  QCOMPARE(changedSpy.count(), 1);
  QCOMPARE(qvariant_cast<e2c::ui::models::AssetLink>(changedSpy.takeFirst().at(0)).id,
           QString("afib-01"));
  QCOMPARE(widget.selectedAsset()->id, QString("afib-01"));
  QCOMPARE(clearedSpy.count(), 0);

  // Removing the last asset clears the selection.
  QVERIFY(fixture.service.removeAsset(buildAssetsById({"afib-01"}).front()) != nullptr);
  QCOMPARE(clearedSpy.count(), 1);
  QCOMPARE(changedSpy.count(), 0);
  QVERIFY(!widget.selectedAsset().has_value());
  QCOMPARE(countSpy.takeLast().at(0).toInt(), 0);
  auto* emptyStateLabel = widget.findChild<QLabel*>("assetRosterEmptyStateLabel");
  QVERIFY(emptyStateLabel != nullptr && !emptyStateLabel->isHidden());
}

void ShellWidgetTests::assetRosterClearsSelectionFilteredOutOfView() {
  qRegisterMetaType<e2c::ui::models::AssetLink>();

  RosterFixture fixture(buildDefaultAssets());
  auto& widget = fixture.roster;
  auto* filterTabs = widget.findChild<QTabBar*>("assetFilterTabs");
  QVERIFY(filterTabs != nullptr);
  QSignalSpy clearedSpy(&widget, &e2c::ui::panels::AssetRosterPanel::selectedAssetCleared);

  // UAV-VARUNA is selected; the USV filter hides it, which clears the shared selection.
  filterTabs->setCurrentIndex(2);
  QCOMPARE(clearedSpy.count(), 1);
  QVERIFY(!widget.selectedAsset().has_value());
  QVERIFY(!fixture.selection.hasSelection());
}

void ShellWidgetTests::addAssetDialogShowsDefaultConnectionForm() {
  e2c::ui::dialogs::AddAssetDialog dialog;
  const auto& defaultAssetType = e2c::domain::assets::defaultAssetTypeDefinition();

  QCOMPARE(dialog.windowTitle(), QString("Add New Asset Link"));

  auto* callsignEdit = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* assetTypeCombo = dialog.findChild<QComboBox*>("assetTypeCombo");
  auto* sysIdSpinBox = dialog.findChild<QSpinBox*>("sysIdSpinBox");
  auto* linkTypeCombo = dialog.findChild<QComboBox*>("linkTypeCombo");
  auto* targetIpEdit = dialog.findChild<QLineEdit*>("targetIpEdit");
  auto* portSpinBox = dialog.findChild<QSpinBox*>("portSpinBox");
  auto* videoStreamUrlEdit = dialog.findChild<QLineEdit*>("videoStreamUrlEdit");

  QVERIFY(callsignEdit != nullptr);
  QVERIFY(assetTypeCombo != nullptr);
  QVERIFY(sysIdSpinBox != nullptr);
  QVERIFY(linkTypeCombo != nullptr);
  QVERIFY(targetIpEdit != nullptr);
  QVERIFY(portSpinBox != nullptr);
  QVERIFY(videoStreamUrlEdit != nullptr);

  QCOMPARE(callsignEdit->placeholderText(),
           QString("e.g. %1").arg(QString::fromStdString(defaultAssetType.exampleCallsign)));
  QCOMPARE(assetTypeCombo->currentText(), QString::fromStdString(defaultAssetType.displayName));
  QCOMPARE(sysIdSpinBox->value(), 1);
  QCOMPARE(linkTypeCombo->currentText(), QString("TCP"));
  QCOMPARE(targetIpEdit->text(), QString("127.0.0.1"));
  QCOMPARE(portSpinBox->value(), 50051);
  QCOMPARE(portSpinBox->maximum(), 65535);
  QVERIFY(videoStreamUrlEdit->text().isEmpty());
}

void ShellWidgetTests::addAssetDialogRequiresTargetForNetworkLinks() {
  e2c::ui::dialogs::AddAssetDialog dialog;

  auto* callsignEdit = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* linkTypeCombo = dialog.findChild<QComboBox*>("linkTypeCombo");
  auto* targetIpEdit = dialog.findChild<QLineEdit*>("targetIpEdit");
  auto* portSpinBox = dialog.findChild<QSpinBox*>("portSpinBox");
  auto* videoStreamUrlEdit = dialog.findChild<QLineEdit*>("videoStreamUrlEdit");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");

  QVERIFY(callsignEdit != nullptr);
  QVERIFY(linkTypeCombo != nullptr);
  QVERIFY(targetIpEdit != nullptr);
  QVERIFY(portSpinBox != nullptr);
  QVERIFY(videoStreamUrlEdit != nullptr);
  QVERIFY(buttonBox != nullptr);

  auto* connectButton = buttonBox->button(QDialogButtonBox::Ok);
  QVERIFY(connectButton != nullptr);

  callsignEdit->setText("UAV-CHARLIE-01");
  QVERIFY(connectButton->isEnabled());

  targetIpEdit->clear();
  QVERIFY(!connectButton->isEnabled());

  linkTypeCombo->setCurrentText("UDP");
  QCOMPARE(portSpinBox->value(), 14550);
  QVERIFY(!connectButton->isEnabled());

  linkTypeCombo->setCurrentText("Serial");
  QCOMPARE(portSpinBox->value(), 115200);
  QCOMPARE(portSpinBox->maximum(), 921600);
  QVERIFY(connectButton->isEnabled());

  linkTypeCombo->setCurrentText("TCP");
  QCOMPARE(portSpinBox->value(), 50051);
  QCOMPARE(portSpinBox->maximum(), 65535);
  QVERIFY(!connectButton->isEnabled());

  targetIpEdit->setText("10.0.0.8");
  QVERIFY(connectButton->isEnabled());

  videoStreamUrlEdit->setText("https://example.com/feed");
  QVERIFY(!connectButton->isEnabled());

  videoStreamUrlEdit->setText("srt://relay.example.com:9000?streamid=asset-01");
  QVERIFY(connectButton->isEnabled());
}

void ShellWidgetTests::addAssetDialogRejectsPortsAssignedToOtherAssets() {
  e2c::ui::dialogs::AddAssetDialog dialog;
  dialog.setUnavailableNetworkEndpoints({e2c::ui::models::networkEndpointKey("127.0.0.1", 50051),
                                         e2c::ui::models::networkEndpointKey("127.0.0.1", 14550)});

  auto* callsignEdit = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* linkTypeCombo = dialog.findChild<QComboBox*>("linkTypeCombo");
  auto* targetIpEdit = dialog.findChild<QLineEdit*>("targetIpEdit");
  auto* portSpinBox = dialog.findChild<QSpinBox*>("portSpinBox");
  auto* portAvailabilityLabel = dialog.findChild<QLabel*>("portAvailabilityLabel");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");

  QVERIFY(callsignEdit != nullptr);
  QVERIFY(linkTypeCombo != nullptr);
  QVERIFY(targetIpEdit != nullptr);
  QVERIFY(portSpinBox != nullptr);
  QVERIFY(portAvailabilityLabel != nullptr);
  QVERIFY(buttonBox != nullptr);
  auto* connectButton = buttonBox->button(QDialogButtonBox::Ok);
  QVERIFY(connectButton != nullptr);

  callsignEdit->setText("UAV-UNIQUE-PORT");
  QCOMPARE(linkTypeCombo->currentText(), QString("TCP"));
  QCOMPARE(portSpinBox->value(), 50051);
  QVERIFY(!connectButton->isEnabled());
  QVERIFY(!portAvailabilityLabel->isHidden());
  QVERIFY(portAvailabilityLabel->text().contains("50051"));

  targetIpEdit->setText("10.0.0.8");
  QVERIFY(connectButton->isEnabled());
  QVERIFY(portAvailabilityLabel->isHidden());

  targetIpEdit->setText("127.0.0.1");
  portSpinBox->setValue(50052);
  QVERIFY(connectButton->isEnabled());
  QVERIFY(portAvailabilityLabel->isHidden());

  // The user-edited port is kept across the link type change.
  linkTypeCombo->setCurrentText("UDP");
  QCOMPARE(portSpinBox->value(), 50052);
  portSpinBox->setValue(14550);
  QVERIFY(!connectButton->isEnabled());
  QVERIFY(portAvailabilityLabel->text().contains("14550"));

  linkTypeCombo->setCurrentText("Serial");
  QCOMPARE(portSpinBox->value(), 115200);
  QVERIFY(connectButton->isEnabled());
  QVERIFY(portAvailabilityLabel->isHidden());
}

void ShellWidgetTests::addAssetDialogAssignsNextAvailableSysId() {
  e2c::ui::dialogs::AddAssetDialog dialog;
  dialog.setUnavailableSysIds({1, 2, 4});

  auto* callsignEdit = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* sysIdSpinBox = dialog.findChild<QSpinBox*>("sysIdSpinBox");
  auto* sysIdAvailabilityLabel = dialog.findChild<QLabel*>("sysIdAvailabilityLabel");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");

  QVERIFY(callsignEdit != nullptr);
  QVERIFY(sysIdSpinBox != nullptr);
  QVERIFY(sysIdAvailabilityLabel != nullptr);
  QVERIFY(buttonBox != nullptr);
  auto* connectButton = buttonBox->button(QDialogButtonBox::Ok);
  QVERIFY(connectButton != nullptr);

  callsignEdit->setText("UAV-NEXT-SYSID");
  QCOMPARE(sysIdSpinBox->value(), 3);
  QVERIFY(connectButton->isEnabled());
  QVERIFY(sysIdAvailabilityLabel->isHidden());

  sysIdSpinBox->setValue(2);
  QVERIFY(!connectButton->isEnabled());
  QVERIFY(!sysIdAvailabilityLabel->isHidden());
  QVERIFY(sysIdAvailabilityLabel->text().contains("2"));

  sysIdSpinBox->setValue(5);
  QVERIFY(connectButton->isEnabled());
  QVERIFY(sysIdAvailabilityLabel->isHidden());
}

void ShellWidgetTests::addAssetDialogOffersManagedPlatformsByAssetType() {
  using e2c::application::platform::PlatformDefinition;
  const QVector<PlatformDefinition> platforms{
      {"ardupilot-uav", "ArduPilot UAV", "uav", "ardupilot", "platforms/ardupilot", "image-a",
       50051, 14550, true, true},
      {"px4-uav", "PX4 UAV", "uav", "px4", "platforms/px4", "image-b", 50052, 14552, true, true}};
  e2c::ui::dialogs::AddAssetDialog dialog(nullptr, nullptr, platforms);

  auto* mode = dialog.findChild<QComboBox*>("connectionModeCombo");
  auto* platform = dialog.findChild<QComboBox*>("managedPlatformCombo");
  auto* assetType = dialog.findChild<QComboBox*>("assetTypeCombo");
  QVERIFY(mode != nullptr);
  QVERIFY(platform != nullptr);
  QVERIFY(assetType != nullptr);
  QCOMPARE(mode->currentData().toBool(), true);
  QCOMPARE(platform->count(), 2);

  assetType->setCurrentIndex(assetType->findData("usv"));
  QCOMPARE(platform->count(), 0);
  QCOMPARE(mode->currentData().toBool(), false);
  const auto* availability = dialog.findChild<QLabel*>("managedAvailabilityLabel");
  QVERIFY(availability != nullptr);
  QVERIFY(!availability->isHidden());
  QVERIFY(availability->text().contains("No local SDK"));
}

void ShellWidgetTests::addAssetDialogAllocatesUniqueManagedUdpPort() {
  using e2c::application::platform::PlatformDefinition;
  const QVector<PlatformDefinition> platforms{{"ardupilot-uav", "ArduPilot UAV", "uav", "ardupilot",
                                               "platforms/ardupilot", "image-a", 50051, 14550, true,
                                               true}};
  e2c::ui::dialogs::AddAssetDialog dialog(nullptr, nullptr, platforms);
  dialog.setUnavailableMavlinkPorts({14550, 14551, 14553});

  auto* callsign = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* mavlinkPort = dialog.findChild<QSpinBox*>("mavlinkPortSpinBox");
  auto* availability = dialog.findChild<QLabel*>("managedAvailabilityLabel");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
  QVERIFY(callsign != nullptr);
  QVERIFY(mavlinkPort != nullptr);
  QVERIFY(availability != nullptr);
  QVERIFY(buttonBox != nullptr);

  QCOMPARE(mavlinkPort->value(), 14552);
  callsign->setText("UAV-UNIQUE-PORT");
  QVERIFY(buttonBox->button(QDialogButtonBox::Ok)->isEnabled());

  mavlinkPort->setValue(14551);
  QVERIFY(!buttonBox->button(QDialogButtonBox::Ok)->isEnabled());
  QVERIFY(availability->text().contains("already assigned"));

  mavlinkPort->setValue(14554);
  QVERIFY(buttonBox->button(QDialogButtonBox::Ok)->isEnabled());
}

void ShellWidgetTests::addAssetDialogRequiresSerialDeviceForManagedServer() {
  using e2c::application::platform::PlatformDefinition;
  const QVector<PlatformDefinition> platforms{{"ardupilot-uav", "ArduPilot UAV", "uav", "ardupilot",
                                               "platforms/ardupilot", "image-a", 50051, 14550, true,
                                               true}};
  e2c::ui::dialogs::AddAssetDialog dialog(nullptr, nullptr, platforms);
  auto* callsign = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* transport = dialog.findChild<QComboBox*>("vehicleTransportCombo");
  auto* serialDevice = dialog.findChild<QLineEdit*>("serialDeviceEdit");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
  QVERIFY(callsign != nullptr);
  QVERIFY(transport != nullptr);
  QVERIFY(serialDevice != nullptr);
  QVERIFY(buttonBox != nullptr);

  callsign->setText("UAV-SERIAL-01");
  transport->setCurrentIndex(transport->findData("serial"));
  QVERIFY(!buttonBox->button(QDialogButtonBox::Ok)->isEnabled());
  serialDevice->setText("/dev/tty.T10_000");
  QVERIFY(buttonBox->button(QDialogButtonBox::Ok)->isEnabled());
  QCOMPARE(dialog.selectedPlatformId(), QString("ardupilot-uav"));
  QCOMPARE(dialog.serialBaudRate(), 57600);
}

void ShellWidgetTests::addAssetDialogDoesNotOfferUnsupportedUuv() {
  e2c::ui::dialogs::AddAssetDialog dialog;
  auto* callsign = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* assetType = dialog.findChild<QComboBox*>("assetTypeCombo");
  auto* linkType = dialog.findChild<QComboBox*>("linkTypeCombo");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
  QVERIFY(callsign != nullptr);
  QVERIFY(assetType != nullptr);
  QVERIFY(linkType != nullptr);
  QVERIFY(buttonBox != nullptr);
  auto* model = qobject_cast<QStandardItemModel*>(assetType->model());
  QVERIFY(model != nullptr);

  const int uavIndex = assetType->findData("uav");
  const int usvIndex = assetType->findData("usv");
  const int uuvIndex = assetType->findData("uuv");
  QVERIFY(uavIndex >= 0);
  QVERIFY(usvIndex >= 0);
  QVERIFY(uuvIndex >= 0);
  QVERIFY(model->item(uavIndex)->isEnabled());
  QVERIFY(model->item(usvIndex)->isEnabled());
  QCOMPARE(assetType->itemText(uavIndex), QString("UAV"));
  QCOMPARE(assetType->itemText(usvIndex), QString("USV"));
  QVERIFY(!model->item(uuvIndex)->isEnabled());
  QCOMPARE(assetType->itemText(uuvIndex), QString("UUV (not supported yet)"));
  QVERIFY(assetType->currentIndex() != uuvIndex);

  // Even if UUV is forced into the combo, the dialog refuses to add it on any link.
  assetType->setCurrentIndex(uuvIndex);
  callsign->setText("UUV-UNSUPPORTED");
  for (const QString& link : {QString("TCP"), QString("UDP"), QString("Serial")}) {
    linkType->setCurrentText(link);
    const QString warning = clickConnectAndCaptureWarning(buttonBox);
    QVERIFY2(warning.startsWith("UUV assets have no vehicle command backend"),
             qPrintable(link + ": " + warning));
    QCOMPARE(dialog.result(), int(QDialog::Rejected));
  }
}

void ShellWidgetTests::addAssetDialogKeepsUserEditedPortWhenLinkTypeChanges() {
  e2c::ui::dialogs::AddAssetDialog dialog;
  auto* linkType = dialog.findChild<QComboBox*>("linkTypeCombo");
  auto* port = dialog.findChild<QSpinBox*>("portSpinBox");
  QVERIFY(linkType != nullptr);
  QVERIFY(port != nullptr);

  // An untouched port follows each link type's default.
  linkType->setCurrentText("UDP");
  QCOMPARE(port->value(), 14550);
  linkType->setCurrentText("TCP");
  QCOMPARE(port->value(), 50051);
  linkType->setCurrentText("UDP");
  QCOMPARE(port->value(), 14550);

  // A user-edited port survives link type changes.
  port->setValue(14560);
  linkType->setCurrentText("TCP");
  QCOMPARE(port->value(), 14560);
  linkType->setCurrentText("UDP");
  QCOMPARE(port->value(), 14560);

  // Serial uses the field as a baud rate, so switching to or from it always resets the value.
  port->setValue(14560);
  linkType->setCurrentText("Serial");
  QCOMPARE(port->value(), 115200);
  linkType->setCurrentText("UDP");
  QCOMPARE(port->value(), 14550);
  linkType->setCurrentText("Serial");
  port->setValue(57600);
  linkType->setCurrentText("TCP");
  QCOMPARE(port->value(), 50051);
  linkType->setCurrentText("UDP");
  QCOMPARE(port->value(), 14550);
  port->setValue(14560);
  linkType->setCurrentText("TCP");
  QCOMPARE(port->value(), 14560);
  linkType->setCurrentText("UDP");

  // Restoring a default value makes the port follow the link type again.
  port->setValue(14550);
  linkType->setCurrentText("TCP");
  QCOMPARE(port->value(), 50051);
}

void ShellWidgetTests::addAssetDialogRejectsManagedServerForAssetTypeWithoutCommandBackend() {
  using e2c::application::platform::PlatformDefinition;
  const QVector<PlatformDefinition> platforms{{"bluerov-uuv", "BlueROV UUV", "uuv", "bluerov",
                                               "platforms/bluerov", "image-u", 50051, 14550, true,
                                               true}};
  e2c::ui::dialogs::AddAssetDialog dialog(nullptr, nullptr, platforms);
  auto* callsign = dialog.findChild<QLineEdit*>("callsignEdit");
  auto* assetType = dialog.findChild<QComboBox*>("assetTypeCombo");
  auto* mode = dialog.findChild<QComboBox*>("connectionModeCombo");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
  QVERIFY(callsign != nullptr);
  QVERIFY(assetType != nullptr);
  QVERIFY(mode != nullptr);
  QVERIFY(buttonBox != nullptr);

  // Force the (disabled) UUV entry and its managed platform: the dialog must refuse it, so
  // MainWindow never builds or starts the platform server.
  assetType->setCurrentIndex(assetType->findData("uuv"));
  mode->setCurrentIndex(0);
  callsign->setText("UUV-MANAGED-01");
  QVERIFY(dialog.usesManagedPlatform());
  QCOMPARE(dialog.selectedPlatformId(), QString("bluerov-uuv"));
  QVERIFY(buttonBox->button(QDialogButtonBox::Ok)->isEnabled());

  const QString warning = clickConnectAndCaptureWarning(buttonBox);
  QVERIFY2(warning.startsWith("UUV assets have no vehicle command backend"), qPrintable(warning));
  QVERIFY(warning.contains("Supported asset types: UAV, USV."));
  QCOMPARE(dialog.result(), int(QDialog::Rejected));
}

void ShellWidgetTests::addAssetDialogAcceptsAssetTypesWithCommandBackend() {
  for (const QString& assetTypeId : {QString("uav"), QString("usv")}) {
    e2c::ui::dialogs::AddAssetDialog dialog;
    auto* callsign = dialog.findChild<QLineEdit*>("callsignEdit");
    auto* assetType = dialog.findChild<QComboBox*>("assetTypeCombo");
    auto* linkType = dialog.findChild<QComboBox*>("linkTypeCombo");
    auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
    QVERIFY(callsign != nullptr);
    QVERIFY(assetType != nullptr);
    QVERIFY(linkType != nullptr);
    QVERIFY(buttonBox != nullptr);

    assetType->setCurrentIndex(assetType->findData(assetTypeId));
    QCOMPARE(assetType->currentData().toString(), assetTypeId);
    linkType->setCurrentText("TCP");
    callsign->setText(assetTypeId.toUpper() + "-TCP-01");

    const QString warning = clickConnectAndCaptureWarning(buttonBox);
    QVERIFY2(warning.isEmpty(), qPrintable(assetTypeId + ": " + warning));
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
  }
}

void ShellWidgetTests::addAssetDialogFitsScreensShorterThanItsForm() {
  using e2c::application::platform::PlatformDefinition;
  using e2c::ui::dialogs::AddAssetDialog;

  // A 1280x752 work area (a 2560x1600 laptop panel at 200 % scaling) is shorter than the form.
  const QSize preferred(640, 900);
  const QSize fitted = AddAssetDialog::fittedDialogSize(preferred, QSize(1280, 752));
  QVERIFY(fitted.height() < 752);
  QCOMPARE(fitted.width(), preferred.width());
  QCOMPARE(AddAssetDialog::fittedDialogSize(preferred, QSize(2560, 1440)), preferred);
  QCOMPARE(AddAssetDialog::fittedDialogSize(preferred, QSize()), preferred);

  const QVector<PlatformDefinition> platforms{{"ardupilot-uav", "ArduPilot UAV", "uav", "ardupilot",
                                               "platforms/ardupilot", "image-a", 50051, 14550, true,
                                               true}};
  AddAssetDialog dialog(nullptr, nullptr, platforms);
  auto* scrollArea = dialog.findChild<QScrollArea*>("addAssetFormScrollArea");
  auto* buttonBox = dialog.findChild<QDialogButtonBox*>("addAssetButtonBox");
  auto* videoEdit = dialog.findChild<QLineEdit*>("videoStreamUrlEdit");
  QVERIFY(scrollArea != nullptr);
  QVERIFY(buttonBox != nullptr);
  QVERIFY(videoEdit != nullptr);
  QVERIFY(scrollArea->isAncestorOf(videoEdit));
  QVERIFY(!scrollArea->isAncestorOf(buttonBox));

  // The dialog must be able to shrink well below its form, keeping the buttons on screen and
  // the rest of the form reachable by scrolling.
  QVERIFY(dialog.minimumHeight() <= 400);
  dialog.show();
  dialog.resize(dialog.width(), 400);
  QVERIFY(QTest::qWaitForWindowExposed(&dialog));
  QTRY_COMPARE(dialog.height(), 400);
  const QRect buttonRect(buttonBox->mapTo(&dialog, QPoint(0, 0)), buttonBox->size());
  QVERIFY(dialog.rect().contains(buttonRect));
  QVERIFY(scrollArea->verticalScrollBar()->maximum() > 0);
}

void ShellWidgetTests::createSwarmDialogEnforcesHomogeneousSelection() {
  auto assets = buildDefaultAssets();
  assets.push_back({"UAV-KAVERI", "uav", 7, "TCP", "127.0.0.1", 50051, "uav-kaveri"});
  assets.push_back({"UAV-GANGA", "uav", 8, "TCP", "127.0.0.1", 50052, "uav-ganga"});
  e2c::ui::dialogs::CreateSwarmDialog dialog(assets);

  auto* list = dialog.findChild<QListWidget*>("swarmAssetList");
  QVERIFY(list != nullptr);
  QCOMPARE(list->count(), 5);
  list->item(0)->setCheckState(Qt::Checked);
  QVERIFY(list->item(0)->flags().testFlag(Qt::ItemIsEnabled));
  QVERIFY(!list->item(1)->flags().testFlag(Qt::ItemIsEnabled));
  QVERIFY(list->item(3)->flags().testFlag(Qt::ItemIsEnabled));
}

void ShellWidgetTests::controlPanelUpdatesCommandsByVehicleType() {
  e2c::ui::panels::ControlPanel widget;

  auto* modeSelector = widget.findChild<QComboBox*>("controlPanelModeSelector");
  auto* missionQueueActions =
      widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("missionQueueActions");
  auto* missionQueuePlaceholderLabel = widget.findChild<QLabel*>("missionQueuePlaceholderLabel");
  auto* missionQueueList = widget.findChild<QListWidget*>("missionQueueList");
  auto* tacticalActions = widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("tacticalActions");

  QVERIFY(modeSelector != nullptr);
  QVERIFY(missionQueueActions != nullptr);
  QVERIFY(missionQueuePlaceholderLabel != nullptr);
  QVERIFY(missionQueueList != nullptr);
  QVERIFY(tacticalActions != nullptr);

  widget.setSelectedAsset({"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550});
  QCOMPARE(modeSelector->count(), 3);
  QCOMPARE(modeSelector->itemText(0), QString("Loiter"));
  QCOMPARE(modeSelector->itemText(2), QString("RTL"));
  QVERIFY(!missionQueuePlaceholderLabel->isHidden());
  QCOMPARE(missionQueuePlaceholderLabel->text(), QString("No mission uploaded."));
  QVERIFY(missionQueueList->isHidden());
  QVERIFY(!missionQueueList->isEnabled());
  QCOMPARE(missionQueueList->count(), 0);
  QVERIFY(missionQueueActions->button("startMission") != nullptr);
  QCOMPARE(missionQueueActions->button("startMission")->text(), QString("Start Mission"));
  QVERIFY(tacticalActions->button("takeoff") != nullptr);
  QVERIFY(tacticalActions->button("rtl") != nullptr);
  QCOMPARE(tacticalActions->button("takeoff")->text(), QString("Takeoff"));
  QCOMPARE(tacticalActions->button("rtl")->text(), QString("RTL"));
  QVERIFY(tacticalActions->button("startPatrol") == nullptr);
  QVERIFY(modeSelector->findText("Guided") < 0);

  widget.setSelectedAsset({"AFIB-01", "usv", 5, "TCP", "192.168.10.50", 5760});
  QCOMPARE(modeSelector->count(), 3);
  QCOMPARE(modeSelector->itemText(0), QString("Patrol"));
  QCOMPARE(modeSelector->itemText(2), QString("RTB"));
  QVERIFY(tacticalActions->button("startPatrol") != nullptr);
  QVERIFY(tacticalActions->button("rtb") != nullptr);
  QCOMPARE(tacticalActions->button("startPatrol")->text(), QString("Start Patrol"));
  QCOMPARE(tacticalActions->button("rtb")->text(), QString("RTB"));
  QVERIFY(!missionQueuePlaceholderLabel->isHidden());
  QCOMPARE(missionQueuePlaceholderLabel->text(), QString("No mission uploaded."));
  QVERIFY(missionQueueList->isHidden());
  QVERIFY(!missionQueueList->isEnabled());
  QCOMPARE(missionQueueList->count(), 0);
  QVERIFY(tacticalActions->button("takeoff") == nullptr);
  QVERIFY(tacticalActions->button("intercept") == nullptr);
  QVERIFY(modeSelector->findText("Intercept") < 0);
  QVERIFY(modeSelector->isEnabled());
  QVERIFY(tacticalActions->isEnabled());
  QVERIFY(missionQueueActions->isEnabled());

  widget.setSelectedAsset({"AUV-BEL-01", "uuv", 6, "Serial", "COM3", 115200});
  QCOMPARE(modeSelector->count(), 3);
  QCOMPARE(modeSelector->itemText(0), QString("Survey"));
  QCOMPARE(modeSelector->itemText(2), QString("Surface"));
  QVERIFY(tacticalActions->button("surface") != nullptr);
  QVERIFY(tacticalActions->button("abortDive") != nullptr);
  QCOMPARE(tacticalActions->button("surface")->text(), QString("Surface"));
  QCOMPARE(tacticalActions->button("abortDive")->text(), QString("Abort Dive"));
  QVERIFY(!missionQueuePlaceholderLabel->isHidden());
  QCOMPARE(missionQueuePlaceholderLabel->text(), QString("No mission uploaded."));
  QVERIFY(missionQueueList->isHidden());
  QVERIFY(!missionQueueList->isEnabled());
  QCOMPARE(missionQueueList->count(), 0);
  QVERIFY(tacticalActions->button("startPatrol") == nullptr);
  QVERIFY(tacticalActions->button("diveToDepth") == nullptr);
  QVERIFY(tacticalActions->button("pingSonar") == nullptr);
  QVERIFY(modeSelector->findText("Dive") < 0);
  // UUV has no command backend: its profile is shown but never as usable.
  QVERIFY(!modeSelector->isEnabled());
  QVERIFY(!tacticalActions->isEnabled());
  QVERIFY(!missionQueueActions->isEnabled());
  auto* typeLabel = widget.findChild<QLabel*>("selectedVehicleTypeLabel");
  QVERIFY(typeLabel != nullptr);
  QCOMPARE(typeLabel->text(), QString("Type: UUV (not supported yet)"));

  widget.setMissionQueueEntries({"Uploaded Mission", "2 waypoints", "Status: Uploaded"}, QString());
  QVERIFY(missionQueuePlaceholderLabel->isHidden());
  QVERIFY(!missionQueueList->isHidden());
  QVERIFY(missionQueueList->isEnabled());
  QCOMPARE(missionQueueList->count(), 3);

  widget.clearSelectedAsset();
  QCOMPARE(modeSelector->count(), 0);
  QVERIFY(!modeSelector->isEnabled());
  QVERIFY(!missionQueueActions->isEnabled());
  QVERIFY(!tacticalActions->isEnabled());
  QVERIFY(!missionQueuePlaceholderLabel->isHidden());
  QCOMPARE(missionQueuePlaceholderLabel->text(), QString("Select an asset to view mission queue."));
  QVERIFY(missionQueueList->isHidden());
  QVERIFY(!missionQueueList->isEnabled());
  QCOMPARE(missionQueueList->count(), 0);
  QVERIFY(missionQueueActions->button("startMission") != nullptr);
  QVERIFY(!missionQueueActions->button("startMission")->isEnabled());
  QVERIFY(tacticalActions->button("surface") == nullptr);
  QVERIFY(tacticalActions->button("abortDive") == nullptr);
  QVERIFY(tacticalActions->button("takeoff") == nullptr);
}

void ShellWidgetTests::topBarEmitsVideoViewSelection() {
  e2c::ui::shell::TopBarWidget widget;
  QSignalSpy spy(&widget, &e2c::ui::shell::TopBarWidget::currentViewChanged);

  auto* tabBar = widget.findChild<QTabBar*>("topBarViews");
  QVERIFY(tabBar != nullptr);

  tabBar->setCurrentIndex(1);

  QCOMPARE(spy.count(), 1);
  QCOMPARE(spy.takeFirst().at(0).toString(),
           QString::fromLatin1(e2c::ui::shell::view_ids::kVideoView));
}

void ShellWidgetTests::mainWindowSwitchesToVideoWorkspace() {
  qputenv("E2C_DISABLE_WEBENGINE_IN_TESTS", "1");
  auto webEngineEnvGuard = qScopeGuard([]() { qunsetenv("E2C_DISABLE_WEBENGINE_IN_TESTS"); });
  e2c::ui::main_window::MainWindow window;

  auto* topBarViews = window.findChild<QTabBar*>("topBarViews");
  auto* workspaceStack = window.findChild<QStackedWidget*>("workspaceStack");

  QVERIFY(topBarViews != nullptr);
  QVERIFY(workspaceStack != nullptr);

  window.show();
  QCoreApplication::processEvents();

  topBarViews->setCurrentIndex(1);
  QCoreApplication::processEvents();

  QVERIFY(dynamic_cast<e2c::ui::panels::VideoWorkspacePanel*>(workspaceStack->currentWidget()) !=
          nullptr);
}

void ShellWidgetTests::mainWindowSwitchesToMissionWorkspace() {
  qputenv("E2C_DISABLE_WEBENGINE_IN_TESTS", "1");
  auto webEngineEnvGuard = qScopeGuard([]() { qunsetenv("E2C_DISABLE_WEBENGINE_IN_TESTS"); });
  e2c::ui::main_window::MainWindow window;

  auto* topBarViews = window.findChild<QTabBar*>("topBarViews");
  auto* sidebarStack = window.findChild<QStackedWidget*>("mapSidebarStack");

  QVERIFY(topBarViews != nullptr);
  QVERIFY(sidebarStack != nullptr);

  window.show();
  QCoreApplication::processEvents();

  // Select by view id, not position: optional tabs (Sensor View) shift the indices.
  for (int index = 0; index < topBarViews->count(); ++index) {
    if (topBarViews->tabData(index).toString() ==
        QString::fromLatin1(e2c::ui::shell::view_ids::kMissionPlanningView)) {
      topBarViews->setCurrentIndex(index);
    }
  }
  QCoreApplication::processEvents();

  QVERIFY(dynamic_cast<e2c::ui::panels::MissionSidebar*>(sidebarStack->currentWidget()) != nullptr);
}

void ShellWidgetTests::missionSidebarShowsMissionLibraryPlaceholders() {
  e2c::ui::panels::MissionSidebar widget;
  auto* emptyStateLabel = widget.findChild<QLabel*>("missionLibraryEmptyStateLabel");

  QStringList texts;
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }
  for (auto* button : widget.findChildren<QPushButton*>()) {
    texts.append(button->text());
  }

  auto* filterTabs = widget.findChild<QTabBar*>("missionFilterTabs");
  auto* createMissionButton = widget.findChild<QPushButton*>("createMissionButton");

  QVERIFY(filterTabs != nullptr);
  QVERIFY(createMissionButton != nullptr);
  QVERIFY(emptyStateLabel != nullptr);
  QCOMPARE(filterTabs->count(), 4);
  QVERIFY(texts.contains("Mission Library"));
  QCOMPARE(emptyStateLabel->text(),
           QString("No saved missions yet. Create one to start planning."));
  QVERIFY(!emptyStateLabel->isHidden());
  QCOMPARE(createMissionButton->text(), QString("Create New Mission"));
}

void ShellWidgetTests::missionSidebarOpensTemplateEditorAndTracksWaypoints() {
  e2c::ui::panels::MissionSidebar widget;
  widget.setMissionTemplates({makeNewTacticalRouteTemplate()});

  auto* templateButton = widget.findChild<QPushButton*>("missionLibraryCard_new-tactical-route");
  QVERIFY(templateButton != nullptr);

  templateButton->click();

  auto* titleEdit = widget.findChild<QLineEdit*>("missionTitleEdit");
  auto* waypointList = widget.findChild<QListWidget*>("missionWaypointList");
  auto* pointCountValue = widget.findChild<QLabel*>("missionPointCountValue");
  auto* plotToggleButton = widget.findChild<QPushButton*>("missionPlotToggleButton");

  QVERIFY(titleEdit != nullptr);
  QVERIFY(waypointList != nullptr);
  QVERIFY(pointCountValue != nullptr);
  QVERIFY(plotToggleButton != nullptr);
  QCOMPARE(titleEdit->text(), QString("New Tactical Route"));
  QCOMPARE(waypointList->count(), 0);
  QCOMPARE(pointCountValue->text(), QString("0 WP"));
  QCOMPARE(plotToggleButton->text(), QString("[ OFF ] Enable Map Click Plotting"));

  widget.addWaypoint(14.76010, 74.12010);
  widget.addWaypoint(14.76120, 74.12140);

  QCOMPARE(waypointList->count(), 2);
  QCOMPARE(pointCountValue->text(), QString("2 WP"));

  widget.setPlotModeEnabled(true);
  QCOMPARE(plotToggleButton->text(), QString("[ ON ] Click Map To Add Waypoints"));
}

void ShellWidgetTests::missionSidebarRejectsInvalidWaypointCoordinates() {
  e2c::ui::panels::MissionSidebar widget;
  widget.setMissionTemplates({makeNewTacticalRouteTemplate()});

  auto* templateButton = widget.findChild<QPushButton*>("missionLibraryCard_new-tactical-route");
  QVERIFY(templateButton != nullptr);
  templateButton->click();

  QSignalSpy draftChangedSpy(&widget, &e2c::ui::panels::MissionSidebar::draftChanged);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();

  widget.addWaypoint(nan, 74.0);
  widget.addWaypoint(14.0, nan);
  widget.addWaypoint(inf, 74.0);
  widget.addWaypoint(14.0, -inf);
  widget.addWaypoint(90.5, 74.0);
  widget.addWaypoint(-90.5, 74.0);
  widget.addWaypoint(14.0, 180.5);
  widget.addWaypoint(14.0, -180.5);

  QCOMPARE(widget.draft().waypoints.size(), 0);
  QCOMPARE(draftChangedSpy.count(), 0);

  widget.addWaypoint(90.0, 180.0);
  widget.addWaypoint(-90.0, -180.0);
  QCOMPARE(widget.draft().waypoints.size(), 2);
  QCOMPARE(draftChangedSpy.count(), 2);
}

void ShellWidgetTests::missionSidebarKeepsSelectedWaypointWhileEditing() {
  e2c::ui::panels::MissionSidebar widget;
  widget.setMissionTemplates({makeNewTacticalRouteTemplate()});

  auto* templateButton = widget.findChild<QPushButton*>("missionLibraryCard_new-tactical-route");
  QVERIFY(templateButton != nullptr);
  templateButton->click();

  widget.addWaypoint(14.76010, 74.12010);
  widget.addWaypoint(14.76120, 74.12140);

  auto* waypointList = widget.findChild<QListWidget*>("missionWaypointList");
  auto* altitudeSpin = widget.findChild<QDoubleSpinBox*>("missionWaypointAltitudeSpin");
  auto* holdTimeSpin = widget.findChild<QDoubleSpinBox*>("missionWaypointHoldTimeSpin");

  QVERIFY(waypointList != nullptr);
  QVERIFY(altitudeSpin != nullptr);
  QVERIFY(holdTimeSpin != nullptr);

  waypointList->setCurrentRow(0);
  QCOMPARE(waypointList->currentRow(), 0);

  altitudeSpin->setValue(72.0);
  QCOMPARE(waypointList->currentRow(), 0);

  holdTimeSpin->setValue(9.0);
  QCOMPARE(waypointList->currentRow(), 0);
}

void ShellWidgetTests::videoWorkspaceShowsMultiStreamPlaceholders() {
  e2c::ui::panels::VideoWorkspacePanel widget;
  auto assets = buildDefaultAssets();
  assets[0].videoStreamUrl = "srt://relay.example.com:9000?streamid=uav-varuna";
  assets[2].videoStreamUrl = "srt://relay.example.com:9000?streamid=auv-bel-01";
  widget.setAssets(assets);

  QStringList texts;
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }

  QVERIFY(texts.contains("All-Domain ISR Multi-Stream"));
  QVERIFY(texts.contains("2 feeds configured"));
  QVERIFY(texts.contains("UAV-VARUNA (UAV)"));
  QVERIFY(texts.contains("AUV-BEL-01 (UUV)"));
  QVERIFY(!texts.contains("AFIB-01 (USV)"));
  QVERIFY(texts.contains("Configured URL: srt://relay.example.com:9000?streamid=uav-varuna"));
  QVERIFY(texts.contains("Configured URL: srt://relay.example.com:9000?streamid=auv-bel-01"));
  QVERIFY(texts.contains("Playback URL: srt://relay.example.com:9000?streamid=uav-varuna"));
  QVERIFY(texts.contains("Playback URL: srt://relay.example.com:9000?streamid=auv-bel-01"));
  QCOMPARE(widget.findChildren<QWidget*>(QRegularExpression("^videoFeedWidget_")).size(), 2);
  QVERIFY(widget.findChild<QPushButton*>("addExternalCameraButton") != nullptr);
}

void ShellWidgetTests::controlPanelLocksIndividualCommandsForActiveSwarm() {
  e2c::ui::panels::ControlPanel widget;
  widget.setSelectedAsset({"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550});

  auto* modeSelector = widget.findChild<QComboBox*>("controlPanelModeSelector");
  auto* lockLabel = widget.findChild<QLabel*>("individualCommandLockLabel");
  auto* masterArmActions =
      widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("masterArmActions");
  auto* missionQueueActions =
      widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("missionQueueActions");
  auto* tacticalActions = widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("tacticalActions");
  auto* homePointActions =
      widget.findChild<e2c::ui::widgets::ActionButtonGroup*>("homePointActions");

  QVERIFY(modeSelector != nullptr);
  QVERIFY(lockLabel != nullptr);
  QVERIFY(masterArmActions != nullptr);
  QVERIFY(missionQueueActions != nullptr);
  QVERIFY(tacticalActions != nullptr);
  QVERIFY(homePointActions != nullptr);
  QVERIFY(modeSelector->isEnabled());

  const QString reason =
      "Individual commands are locked while this vehicle is controlled by Test Swarm.";
  widget.setIndividualCommandsEnabled(false, reason);

  QVERIFY(!modeSelector->isEnabled());
  QVERIFY(!masterArmActions->isEnabled());
  QVERIFY(!missionQueueActions->isEnabled());
  QVERIFY(!tacticalActions->isEnabled());
  QVERIFY(!homePointActions->isEnabled());
  QVERIFY(!lockLabel->isHidden());
  QCOMPARE(lockLabel->text(), reason);

  widget.setIndividualCommandsEnabled(true);
  QVERIFY(modeSelector->isEnabled());
  QVERIFY(masterArmActions->isEnabled());
  QVERIFY(missionQueueActions->isEnabled());
  QVERIFY(tacticalActions->isEnabled());
  QVERIFY(homePointActions->isEnabled());
  QVERIFY(lockLabel->isHidden());
}

void ShellWidgetTests::telemetryPanelShowsTelemetryPlaceholders() {
  e2c::ui::panels::TelemetryPanel widget;

  QStringList texts;
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }

  QVERIFY(texts.contains("SPEED"));
  QVERIFY(texts.contains("ALT"));
  QVERIFY(texts.contains("HDG"));
  QVERIFY(texts.contains("BATTERY"));
  QVERIFY(texts.contains("CAMERA FEED"));
  QVERIFY(texts.contains("PRIMARY FLIGHT DISPLAY"));
  QVERIFY(widget.findChild<QWidget*>("telemetryCameraPlaceholder") != nullptr);
  QVERIFY(widget.findChild<QWidget*>("telemetryPfdCard") != nullptr);
  QVERIFY(widget.findChild<QWidget*>("telemetryAttitudeIndicator") != nullptr);
}

void ShellWidgetTests::telemetryPanelShowsSelectedAssetVideoFeedControls() {
  e2c::ui::panels::TelemetryPanel widget;
  auto asset = buildDefaultAssets().front();

  auto* configureVideoButton = widget.findChild<QPushButton*>("telemetryConfigureVideoButton");
  QVERIFY(configureVideoButton != nullptr);
  QVERIFY(configureVideoButton->isHidden());

  widget.setSelectedAsset(asset);

  QVERIFY(!configureVideoButton->isHidden());
  QCOMPARE(configureVideoButton->text(), QString("Add Video Feed"));

  asset.videoStreamUrl = "srt://relay.example.com:9000?streamid=uav-varuna";
  widget.setSelectedAsset(asset);

  QStringList texts;
  for (auto* label : widget.findChildren<QLabel*>()) {
    texts.append(label->text());
  }

  QCOMPARE(configureVideoButton->text(), QString("Update Video Feed"));
  QVERIFY(texts.contains("CAMERA FEED | UAV-VARUNA"));
  QVERIFY(texts.contains("Source: srt://relay.example.com:9000?streamid=uav-varuna"));
}

void ShellWidgetTests::telemetryPanelShowsPlaceholderForNonFiniteValues() {
  e2c::ui::panels::TelemetryPanel widget;
  e2c::application::vehicle::TelemetrySnapshot telemetry;
  telemetry.relativeAltitudeMeters = std::numeric_limits<double>::quiet_NaN();
  telemetry.airspeedMetersPerSecond = std::numeric_limits<double>::infinity();
  telemetry.groundSpeedMetersPerSecond = std::numeric_limits<double>::quiet_NaN();
  telemetry.voltageVolts = -std::numeric_limits<double>::infinity();
  telemetry.headingDeg = 90.0;

  widget.setTelemetry(telemetry);

  const auto textOf = [&widget](const char* name) {
    auto* label = widget.findChild<QLabel*>(name);
    return label != nullptr ? label->text() : QString("<missing>");
  };

  QCOMPARE(textOf("telemetryRelativeAltitudeValue"), QString("--"));
  QCOMPARE(textOf("telemetryAirspeedValue"), QString("--"));
  QCOMPARE(textOf("telemetryVoltageValue"), QString("--"));
  QCOMPARE(textOf("telemetryHeadingValue"), QString("90.00 deg"));
  for (auto* label : widget.findChildren<QLabel*>()) {
    QVERIFY2(!label->text().contains("nan", Qt::CaseInsensitive), qPrintable(label->text()));
    QVERIFY2(!label->text().contains("inf", Qt::CaseInsensitive), qPrintable(label->text()));
  }
}

void ShellWidgetTests::telemetryPanelDisplaysLiveTelemetryValues() {
  e2c::ui::panels::TelemetryPanel widget;
  e2c::application::vehicle::TelemetrySnapshot telemetry;
  telemetry.latitudeDeg = -35.363262;
  telemetry.longitudeDeg = 149.165237;
  telemetry.absoluteAltitudeMeters = 584.08;
  telemetry.relativeAltitudeMeters = -0.00;
  telemetry.headingDeg = 0.40;
  telemetry.groundSpeedMetersPerSecond = 0.02;
  telemetry.airspeedMetersPerSecond = 0.02;
  telemetry.xVelocityMetersPerSecond = -0.01;
  telemetry.yVelocityMetersPerSecond = 0.01;
  telemetry.zVelocityMetersPerSecond = 0.00;
  telemetry.voltageVolts = 12.60;
  telemetry.remainingPercent = 10000.0;
  telemetry.gpsFixType = 6;
  telemetry.satellites = 10;
  telemetry.hdop = 1.21;
  telemetry.vdop = 2.00;
  telemetry.rollDeg = 0.07;
  telemetry.pitchDeg = 0.05;
  telemetry.yawDeg = -5.14;
  telemetry.statusSeverity = 0;
  telemetry.statusMessage = "";
  telemetry.linkConnected = true;
  telemetry.linkRssi = 255;
  telemetry.linkLatencyMs = 0;
  telemetry.homeLatitudeDeg = -35.363262;
  telemetry.homeLongitudeDeg = 149.165237;
  telemetry.homeAltitudeMeters = 584.09;
  telemetry.homeValid = true;
  telemetry.flightMode = "STABILIZED";
  telemetry.armed = false;
  telemetry.timestampMs = 1775205275189ULL;

  widget.setTelemetry(telemetry);

  auto* headingValue = widget.findChild<QLabel*>("telemetryHeadingValue");
  auto* airspeedValue = widget.findChild<QLabel*>("telemetryAirspeedValue");
  auto* xVelocityValue = widget.findChild<QLabel*>("telemetryXVelocityValue");
  auto* armedValue = widget.findChild<QLabel*>("telemetryArmedValue");
  auto* latitudeValue = widget.findChild<QLabel*>("telemetryLatitudeValue");
  auto* voltageValue = widget.findChild<QLabel*>("telemetryVoltageValue");
  auto* modeValue = widget.findChild<QLabel*>("telemetryModeValue");
  auto* homeValidValue = widget.findChild<QLabel*>("telemetryHomeValidValue");
  auto* severityValue = widget.findChild<QLabel*>("telemetryStatusSeverityValue");
  auto* messageValue = widget.findChild<QLabel*>("telemetryStatusMessageValue");
  auto* linkConnectedValue = widget.findChild<QLabel*>("telemetryLinkConnectedValue");
  auto* linkRssiValue = widget.findChild<QLabel*>("telemetryLinkRssiValue");
  auto* linkLatencyValue = widget.findChild<QLabel*>("telemetryLinkLatencyValue");
  auto* timestampValue = widget.findChild<QLabel*>("telemetryTimestampValue");

  QVERIFY(headingValue != nullptr);
  QVERIFY(airspeedValue != nullptr);
  QVERIFY(xVelocityValue != nullptr);
  QVERIFY(armedValue != nullptr);
  QVERIFY(latitudeValue != nullptr);
  QVERIFY(voltageValue != nullptr);
  QVERIFY(modeValue != nullptr);
  QVERIFY(homeValidValue != nullptr);
  QVERIFY(severityValue != nullptr);
  QVERIFY(messageValue != nullptr);
  QVERIFY(linkConnectedValue != nullptr);
  QVERIFY(linkRssiValue != nullptr);
  QVERIFY(linkLatencyValue != nullptr);
  QVERIFY(timestampValue != nullptr);

  QCOMPARE(headingValue->text(), QString("0.40 deg"));
  QCOMPARE(airspeedValue->text(), QString("0.02 m/s"));
  QCOMPARE(xVelocityValue->text(), QString("-0.01 m/s"));
  QCOMPARE(armedValue->text(), QString("False"));
  QCOMPARE(latitudeValue->text(), QString("-35.363262"));
  QCOMPARE(voltageValue->text(), QString("12.60 V"));
  QCOMPARE(modeValue->text(), QString("STABILIZED"));
  QCOMPARE(homeValidValue->text(), QString("True"));
  QCOMPARE(severityValue->text(), QString("0"));
  QCOMPARE(messageValue->text(), QString(""));
  QCOMPARE(linkConnectedValue->text(), QString("True"));
  QCOMPARE(linkRssiValue->text(), QString("255"));
  QCOMPARE(linkLatencyValue->text(), QString("0 ms"));
  QVERIFY(timestampValue->text().contains("UTC"));
}

void ShellWidgetTests::rightSidebarShowsControlAndTelemetryTabs() {
  e2c::ui::panels::RightSidebar widget;

  auto* tabs = widget.findChild<QTabWidget*>();
  QVERIFY(tabs != nullptr);
  QCOMPARE(tabs->count(), 3);
  QCOMPARE(tabs->tabText(0), QString("Control"));
  QCOMPARE(tabs->tabText(1), QString("Telemetry"));
  QCOMPARE(tabs->tabText(2), QString("Swarms"));
}

void ShellWidgetTests::swarmPanelDisplaysGroupAndSafeControls() {
  e2c::ui::panels::SwarmPanel panel;
  e2c::ui::panels::SwarmGroupView view;
  view.definition.id = "alpha";
  view.definition.name = "Alpha";
  view.definition.assetTypeId = "uav";
  view.definition.memberAssetIds = {"a", "b", "c"};
  view.definition.config = e2c::domain::swarm::defaultUavBoidsConfig();
  view.definition.destination = e2c::domain::navigation::GeoPoint{12.0, 77.0, 0.0};
  view.definition.commonRelativeAltitudeMeters = 10.0;
  view.status = "Destination reached. Holding position and altitude.";
  view.memberLabels = {"A — connected", "B — connected", "C — connected"};
  panel.setGroups({view});

  auto* memberList = panel.findChild<QListWidget*>("swarmMemberList");
  auto* status = panel.findChild<QLabel*>("swarmStatusLabel");
  auto* separation = panel.findChild<QDoubleSpinBox*>("swarmSeparationSpin");
  auto* altitude = panel.findChild<QDoubleSpinBox*>("swarmRelativeAltitudeSpin");
  auto* start = panel.findChild<QPushButton*>("startSwarmButton");
  auto* arm = panel.findChild<QPushButton*>("armSwarmButton");
  auto* takeoff = panel.findChild<QPushButton*>("takeoffSwarmButton");
  auto* land = panel.findChild<QPushButton*>("landSwarmButton");
  auto* disarm = panel.findChild<QPushButton*>("disarmSwarmButton");
  auto* returnToLaunch = panel.findChild<QPushButton*>("returnSwarmButton");
  auto* stop = panel.findChild<QPushButton*>("stopSwarmButton");
  QVERIFY(memberList != nullptr);
  QVERIFY(status != nullptr);
  QVERIFY(status->text().contains("Holding position"));
  QVERIFY(returnToLaunch != nullptr);
  QVERIFY(arm != nullptr);
  QVERIFY(takeoff != nullptr);
  QVERIFY(land != nullptr);
  QVERIFY(disarm != nullptr);
  QCOMPARE(returnToLaunch->text(), QString("RTL to Set Homes"));
  QVERIFY(returnToLaunch->toolTip().contains("configured vehicle home"));
  QVERIFY(stop != nullptr);
  QCOMPARE(memberList->count(), 3);
  QCOMPARE(separation->value(), 15.0);
  QCOMPARE(altitude->value(), 10.0);
  QCOMPARE(altitude->minimum(), 10.0);
  QCOMPARE(altitude->suffix(), QString(" m"));
  QVERIFY(start->isEnabled());
  QVERIFY(arm->isEnabled());
  QVERIFY(takeoff->isEnabled());
  QVERIFY(land->isEnabled());
  QVERIFY(disarm->isEnabled());
  QVERIFY(returnToLaunch->isEnabled());
  QVERIFY(stop->isEnabled());

  view.state = e2c::domain::swarm::SwarmRunState::Running;
  panel.setGroups({view});
  QVERIFY(!start->isEnabled());
  QVERIFY(!arm->isEnabled());
  QVERIFY(!takeoff->isEnabled());
  QVERIFY(land->isEnabled());
  QVERIFY(!disarm->isEnabled());
  QVERIFY(returnToLaunch->isEnabled());
  QVERIFY(stop->isEnabled());

  view.state = e2c::domain::swarm::SwarmRunState::Preparing;
  panel.setGroups({view});
  QVERIFY(!land->isEnabled());
  QVERIFY(returnToLaunch->isEnabled());
  QVERIFY(stop->isEnabled());

  view.state = e2c::domain::swarm::SwarmRunState::Completed;
  panel.setGroups({view});
  QVERIFY(start->isEnabled());
  QVERIFY(arm->isEnabled());
  QVERIFY(takeoff->isEnabled());
  QVERIFY(land->isEnabled());
  QVERIFY(disarm->isEnabled());
  QVERIFY(returnToLaunch->isEnabled());
  QVERIFY(stop->isEnabled());
}

void ShellWidgetTests::swarmPanelPreservesFocusedConfigurationEdits() {
  e2c::ui::panels::SwarmPanel panel;
  e2c::ui::panels::SwarmGroupView view;
  view.definition.id = "alpha";
  view.definition.name = "Alpha";
  view.definition.assetTypeId = "usv";
  view.definition.memberAssetIds = {"a", "b", "c"};
  view.definition.config = e2c::domain::swarm::defaultUsvBoidsConfig();
  panel.setGroups({view});
  panel.show();

  auto* separation = panel.findChild<QDoubleSpinBox*>("swarmSeparationSpin");
  QVERIFY(separation != nullptr);
  auto* separationEditor = separation->findChild<QLineEdit*>();
  QVERIFY(separationEditor != nullptr);
  panel.activateWindow();
  separationEditor->setFocus();
  QTRY_VERIFY(separationEditor->hasFocus());
  separation->setValue(22.0);
  view.error = "Unrelated status update";
  panel.setGroups({view});
  QCOMPARE(separation->value(), 22.0);

  view.definition.config.separationDistanceMeters = 18.0;
  panel.setGroups({view});
  QCOMPARE(separation->value(), 22.0);
  separationEditor->clearFocus();
  panel.setGroups({view});
  QCOMPARE(separation->value(), 18.0);
}

QTEST_MAIN(ShellWidgetTests)

#include "ShellWidgetTests.moc"
