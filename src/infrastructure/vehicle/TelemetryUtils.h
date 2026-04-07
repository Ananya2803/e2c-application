#pragma once

#include <QtCore/QByteArrayView>

#include <optional>

namespace e2c::infrastructure::vehicle {

std::optional<int> parseCounterBytes(QByteArrayView bytes);

} // namespace e2c::infrastructure::vehicle
