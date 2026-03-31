#pragma once

#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;

namespace e2c::ui::dialogs {

class AddAssetDialog : public QDialog {
  Q_OBJECT

public:
  explicit AddAssetDialog(QWidget* parent = nullptr);

private:
  QLineEdit* callsignEdit_ = nullptr;
  QComboBox* assetTypeCombo_ = nullptr;
  QSpinBox* sysIdSpinBox_ = nullptr;
  QComboBox* linkTypeCombo_ = nullptr;
  QLineEdit* targetIpEdit_ = nullptr;
  QSpinBox* portSpinBox_ = nullptr;
};

} // namespace e2c::ui::dialogs
