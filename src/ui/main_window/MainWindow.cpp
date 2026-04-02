#include "ui/main_window/MainWindow.h"

#include "ui/dialogs/AddAssetDialog.h"
#include "ui/panels/AssetRosterPanel.h"
#include "ui/panels/MapWorkspacePanel.h"
#include "ui/panels/RightSidebar.h"
#include "ui/shell/StatusStripWidget.h"
#include "ui/shell/TopBarWidget.h"
#include "ui/theme/UiTokens.h"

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
  layout->addWidget(new shell::TopBarWidget(root));
  layout->addWidget(buildWorkspace(), 1);
  layout->addWidget(new shell::StatusStripWidget(root));

  return root;
}

QWidget* MainWindow::buildWorkspace() {
  auto* splitter = new QSplitter(Qt::Horizontal, this);
  assetPanel_ = new panels::AssetRosterPanel(splitter);
  auto* mapPanel = new panels::MapWorkspacePanel(splitter);
  auto* rightSidebar = new panels::RightSidebar(splitter);

  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(theme::kSplitterHandleWidth);
  splitter->addWidget(assetPanel_);
  splitter->addWidget(mapPanel);
  splitter->addWidget(rightSidebar);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setStretchFactor(2, 0);
  splitter->setCollapsible(0, false);
  splitter->setCollapsible(1, false);
  splitter->setCollapsible(2, false);
  splitter->setSizes({300, 900, 360});

  connect(assetPanel_, &panels::AssetRosterPanel::addAssetRequested, this,
          &MainWindow::showAddAssetDialog);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetChanged, rightSidebar,
          &panels::RightSidebar::setSelectedAsset);
  connect(assetPanel_, &panels::AssetRosterPanel::selectedAssetCleared, rightSidebar,
          &panels::RightSidebar::clearSelectedAsset);

  if (const auto selectedAsset = assetPanel_->selectedAsset(); selectedAsset.has_value()) {
    rightSidebar->setSelectedAsset(*selectedAsset);
  } else {
    rightSidebar->clearSelectedAsset();
  }

  return splitter;
}

void MainWindow::showAddAssetDialog() {
  dialogs::AddAssetDialog dialog(this);
  if (dialog.exec() != QDialog::Accepted || assetPanel_ == nullptr) {
    return;
  }

  assetPanel_->addAsset(dialog.assetLink());
}

} // namespace e2c::ui::main_window
