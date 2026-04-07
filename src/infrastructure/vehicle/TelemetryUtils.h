#pragma once

#include <QtCore/QByteArrayView>

namespace e2c::infrastructure::vehicle {

int parseCounterBytes(QByteArrayView bytes);

} // namespace e2c::infrastructure::vehicle
