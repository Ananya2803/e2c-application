#pragma once

#include "domain/navigation/GeoPoint.h"

#include <functional>
#include <optional>

namespace e2c::ui::helpers {

// The operator's answer when asked whether a target already plotted on the map
// should be used for the current "Goto Location" action.
enum class PlottedGotoTargetChoice {
  GoToPlottedTarget,
  PickNewTarget,
  Cancel,
};

struct ManualGotoTargetResolution {
  enum class Action {
    // Start a fresh target pick on the map; nothing is sent yet.
    PickTargetOnMap,
    // Send the vehicle to `target`, which the operator confirmed for this goto.
    Dispatch,
    // The operator cancelled the goto.
    Abort,
  };

  Action action = Action::PickTargetOnMap;
  std::optional<domain::navigation::GeoPoint> target;
};

// Decides what the manual "Goto Location" action does with a target that was
// plotted on the map before the action started. Such a target may be stale, so
// it is only dispatched when the operator explicitly confirms that exact point
// for this goto. Without a plotted target, or without a way to ask, the action
// falls back to a fresh pick on the map.
inline ManualGotoTargetResolution resolveManualGotoTarget(
    const std::optional<domain::navigation::GeoPoint>& plottedTarget,
    const std::function<PlottedGotoTargetChoice(const domain::navigation::GeoPoint&)>&
        confirmPlottedTarget) {
  using Action = ManualGotoTargetResolution::Action;
  if (!plottedTarget.has_value() || !confirmPlottedTarget) {
    return {Action::PickTargetOnMap, std::nullopt};
  }

  switch (confirmPlottedTarget(*plottedTarget)) {
  case PlottedGotoTargetChoice::GoToPlottedTarget:
    return {Action::Dispatch, *plottedTarget};
  case PlottedGotoTargetChoice::Cancel:
    return {Action::Abort, std::nullopt};
  case PlottedGotoTargetChoice::PickNewTarget:
    break;
  }

  return {Action::PickTargetOnMap, std::nullopt};
}

} // namespace e2c::ui::helpers
