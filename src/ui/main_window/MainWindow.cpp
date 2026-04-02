#include "ui/main_window/MainWindow.h"

#include "ui/dialogs/AddAssetDialog.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/MapWorkspacePanel.h"
#include "ui/panels/RightSidebar.h"
#include "ui/panels/VideoWorkspacePanel.h"
#include "ui/shell/StatusStripWidget.h"
#include "ui/shell/TopBarWidget.h"
#include "ui/theme/UiTokens.h"

#include <QFont>
#include <QLabel>
#include <QStackedWidget>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>

namespace e2c::ui::main_window {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle("e2c");
  resize(1600, 920);
  setCentralWidget(buildCentralShell());
}

QWidget* MainWindow::buildCentralShell() {
  auto* root = new QWidget(this);

  auto* layout = new QVBoxLayout(root);
  layout->setContentsMargins(theme::kShellPadding, theme::kShellPadding, theme::kShellPadding,
                             theme::kShellPadding);
  layout->setSpacing(theme::kShellSpacing);
  auto* topBar = new shell::TopBarWidget(root);
  connect(topBar, &shell::TopBarWidget::currentViewChanged, this,
          &MainWindow::setCurrentWorkspaceView);
  layout->addWidget(topBar);
  layout->addWidget(buildWorkspace(), 1);
  layout->addWidget(new shell::StatusStripWidget(root));

  return root;
}

QWidget* MainWindow::buildPlaceholderWorkspace(const QString& title, const QString& description) {
  auto* placeholder = new QWidget(this);
  QString objectNameBase = title;
  objectNameBase.remove(' ');
  placeholder->setObjectName(QString("%1WorkspacePanel").arg(objectNameBase.toLower()));
  auto* layout = new QVBoxLayout(placeholder);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* titleLabel = new QLabel(title, placeholder);
  QFont titleFont = titleLabel->font();
  titleFont.setBold(true);
  if (titleFont.pointSizeF() > 0.0) {
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2.0);
  }
  titleLabel->setFont(titleFont);

  auto* descriptionLabel = new QLabel(description, placeholder);
  descriptionLabel->setWordWrap(true);

  layout->addWidget(titleLabel);
  layout->addWidget(descriptionLabel);
  layout->addStretch();

  return placeholder;
}

QWidget* MainWindow::buildWorkspace() {
  auto* workspaceSplitter = new QSplitter(Qt::Horizontal, this);
  assetPanel_ = new panels::AssetRosterPanel(workspaceSplitter);
  workspaceStack_ = new QStackedWidget(workspaceSplitter);
  workspaceStack_->setObjectName("workspaceStack");

  auto* flyWorkspace = new QSplitter(Qt::Horizontal, workspaceStack_);
  auto* mapPanel = new panels::MapWorkspacePanel(flyWorkspace);
  rightSidebar_ = new panels::RightSidebar(flyWorkspace);

  flyWorkspace->setChildrenCollapsible(false);
  flyWorkspace->setHandleWidth(theme::kSplitterHandleWidth);
  flyWorkspace->addWidget(mapPanel);
  flyWorkspace->addWidget(rightSidebar_);
  flyWorkspace->setStretchFactor(0, 1);
  flyWorkspace->setStretchFactor(1, 0);
  flyWorkspace->setCollapsible(0, false);
  flyWorkspace->setCollapsible(1, false);
  flyWorkspace->setSizes({900, 360});

  workspaceStack_->addWidget(flyWorkspace);
  workspaceStack_->addWidget(new panels::VideoWorkspacePanel(workspaceStack_));
  workspaceStack_->addWidget(
      buildPlaceholderWorkspace("Mission Planning", "Mission planning workspace placeholder."));
  workspaceStack_->addWidget(
      buildPlaceholderWorkspace("Replay View", "Replay workspace placeholder."));

  workspaceSplitter->setChildrenCollapsible(false);
  workspaceSplitter->setHandleWidth(theme::kSplitterHandleWidth);
  workspaceSplitter->addWidget(assetPanel_);
  workspaceSplitter->addWidget(workspaceStack_);
  workspaceSplitter->setStretchFactor(0, 0);
  workspaceSplitter->setStretchFactor(1, 1);
  workspaceSplitter->setCollapsible(0, false);
  workspaceSplitter->setCollapsible(1, false);
  workspaceSplitter->setSizes({300, 1260});

  connect(assetPanel_, &panels::AssetRosterPanel::addAssetRequested, this,
          &MainWindow::showAddAssetDialog);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, rightSidebar_,
          &panels::RightSidebar::setSelectedAsset);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, rightSidebar_,
          &panels::RightSidebar::clearSelectedAsset);

  if (const auto selectedAsset = assetPanel_->selectedAsset(); selectedAsset.has_value()) {
    rightSidebar_->setSelectedAsset(*selectedAsset);
  } else {
    rightSidebar_->clearSelectedAsset();
  }

  setCurrentWorkspaceView(0);

  return workspaceSplitter;
}

void MainWindow::setCurrentWorkspaceView(int index) {
  if (workspaceStack_ == nullptr) {
    return;
  }

  const int safeIndex = index >= 0 && index < workspaceStack_->count() ? index : 0;
  workspaceStack_->setCurrentIndex(safeIndex);
}

void MainWindow::showAddAssetDialog() {
  dialogs::AddAssetDialog dialog(this);
  if (dialog.exec() != QDialog::Accepted || assetPanel_ == nullptr) {
    return;
  }

  assetPanel_->addAsset(dialog.assetLink());
}

} // namespace e2c::ui::main_window
