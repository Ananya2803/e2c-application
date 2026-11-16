#pragma once

#include "application/voice/AssetDirectory.h"

#include <functional>
#include <utility>

namespace e2c::ui::voice {

// AssetDirectory implemented over callbacks so MainWindow keeps sole ownership of its
// AssetConnection list; the voice layer only ever sees live lookups.
class MainWindowAssetDirectory : public application::voice::AssetDirectory {
public:
  using AssetLister = std::function<std::vector<application::voice::VoiceAssetInfo>()>;
  using ApiResolver =
      std::function<application::vehicle::VehicleCommandApi*(const QString& callsign)>;

  MainWindowAssetDirectory(AssetLister lister, ApiResolver resolver)
      : lister_(std::move(lister)), resolver_(std::move(resolver)) {}

  std::vector<application::voice::VoiceAssetInfo> listAssets() const override {
    return lister_();
  }

  application::vehicle::VehicleCommandApi* apiForCallsign(const QString& callsign) override {
    return resolver_(callsign);
  }

private:
  AssetLister lister_;
  ApiResolver resolver_;
};

} // namespace e2c::ui::voice
