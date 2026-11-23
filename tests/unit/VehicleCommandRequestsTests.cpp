#include "infrastructure/vehicle/VehicleCommandRequests.h"

#include <QtTest/QtTest>

#include <cstdint>

namespace qt_uav = ::e2c::gcs::asset::uav::common;
namespace native_uav = ::e2c::nativegrpc::asset::uav::common;
namespace native_usv = ::e2c::nativegrpc::asset::usv::common;

using e2c::domain::navigation::GeoPoint;
using namespace e2c::infrastructure::vehicle;

namespace {

// Chosen so that the degE7 encoding exercises rounding in both directions without sitting on a
// .5 boundary.
const GeoPoint kTarget{47.39774186, -122.08431937, 32.75};
constexpr std::int32_t kTargetLatitudeDegE7 = 473977419;
constexpr std::int32_t kTargetLongitudeDegE7 = -1220843194;

template <typename Item> void verifyNativeGotoItem(const Item& item) {
  QCOMPARE(item.seq(), 0U);
  QCOMPARE(item.frame(), 3U);    // MAV_FRAME_GLOBAL_RELATIVE_ALT
  QCOMPARE(item.command(), 16U); // MAV_CMD_NAV_WAYPOINT
  QCOMPARE(item.current(), 1U);
  QCOMPARE(item.autocontinue(), 1U);
  QCOMPARE(item.param1(), 0.0F);
  QCOMPARE(item.param2(), 0.0F);
  QCOMPARE(item.param3(), 0.0F);
  QCOMPARE(item.param4(), 0.0F);
  QCOMPARE(item.x(), kTargetLatitudeDegE7);
  QCOMPARE(item.y(), kTargetLongitudeDegE7);
  QCOMPARE(item.z(), 32.75F);
  QCOMPARE(item.mission_type(), 0U);
}

template <typename Request> void verifyNativeHome(const Request& request) {
  QVERIFY(request.has_msl_position());
  const auto& position = request.msl_position();
  QCOMPARE(position.lat_deg(), kTarget.latitude);
  QCOMPARE(position.lon_deg(), kTarget.longitude);
  QCOMPARE(position.alt_m(), 32.75F);
  QCOMPARE(position.valid(), 1U);
}

} // namespace

class VehicleCommandRequestsTests : public QObject {
  Q_OBJECT

private slots:
  void armAndDisarmEncodeForceFlag();
  void takeoffEncodesAltitudeAsFloat();
  void setHomeFillsEveryBackend();
  void gotoLocationFillsEveryBackend();
};

void VehicleCommandRequestsTests::armAndDisarmEncodeForceFlag() {
  for (const bool force : {false, true}) {
    const std::uint32_t expected = force ? 1U : 0U;

    qt_uav::ArmRequest qtArm;
    fillArmRequest(qtArm, force);
    QCOMPARE(static_cast<std::uint32_t>(qtArm.force()), expected);
    native_uav::ArmRequest uavArm;
    fillArmRequest(uavArm, force);
    QCOMPARE(uavArm.force(), expected);
    native_usv::ArmRequest usvArm;
    fillArmRequest(usvArm, force);
    QCOMPARE(usvArm.force(), expected);

    qt_uav::DisarmRequest qtDisarm;
    fillDisarmRequest(qtDisarm, force);
    QCOMPARE(static_cast<std::uint32_t>(qtDisarm.force()), expected);
    native_uav::DisarmRequest uavDisarm;
    fillDisarmRequest(uavDisarm, force);
    QCOMPARE(uavDisarm.force(), expected);
    native_usv::DisarmRequest usvDisarm;
    fillDisarmRequest(usvDisarm, force);
    QCOMPARE(usvDisarm.force(), expected);
  }
}

void VehicleCommandRequestsTests::takeoffEncodesAltitudeAsFloat() {
  qt_uav::TakeoffRequest qtRequest;
  fillTakeoffRequest(qtRequest, 12.5);
  QCOMPARE(static_cast<float>(qtRequest.altitude()), 12.5F);

  native_uav::TakeoffRequest uavRequest;
  fillTakeoffRequest(uavRequest, 12.5);
  QCOMPARE(uavRequest.altitude(), 12.5F);
}

void VehicleCommandRequestsTests::setHomeFillsEveryBackend() {
  qt_uav::SetHomeRequest qtRequest;
  fillSetHomeRequest(qtRequest, kTarget);
  // The Qt request has always carried the home latitude/longitude at float precision.
  QCOMPARE(static_cast<double>(qtRequest.mslPosition().latDeg()),
           static_cast<double>(static_cast<float>(kTarget.latitude)));
  QCOMPARE(static_cast<double>(qtRequest.mslPosition().lonDeg()),
           static_cast<double>(static_cast<float>(kTarget.longitude)));
  QCOMPARE(static_cast<float>(qtRequest.mslPosition().altM()), 32.75F);
  QCOMPARE(static_cast<std::uint32_t>(qtRequest.mslPosition().valid()), 1U);

  native_uav::SetHomeRequest uavRequest;
  fillSetHomeRequest(uavRequest, kTarget);
  verifyNativeHome(uavRequest);

  native_usv::SetHomeRequest usvRequest;
  fillSetHomeRequest(usvRequest, kTarget);
  verifyNativeHome(usvRequest);
}

void VehicleCommandRequestsTests::gotoLocationFillsEveryBackend() {
  qt_uav::GotoLocationRequest qtRequest;
  fillGotoLocationRequest(qtRequest, kTarget);
  const auto& qtItem = qtRequest.item();
  QCOMPARE(static_cast<std::uint32_t>(qtItem.seq()), 0U);
  QCOMPARE(static_cast<std::uint32_t>(qtItem.frame()), 3U);
  QCOMPARE(static_cast<std::uint32_t>(qtItem.command()), 16U);
  QCOMPARE(static_cast<std::uint32_t>(qtItem.current()), 1U);
  QCOMPARE(static_cast<std::uint32_t>(qtItem.autocontinue()), 1U);
  QCOMPARE(static_cast<float>(qtItem.param1()), 0.0F);
  QCOMPARE(static_cast<float>(qtItem.param2()), 0.0F);
  QCOMPARE(static_cast<float>(qtItem.param3()), 0.0F);
  QCOMPARE(static_cast<float>(qtItem.param4()), 0.0F);
  QCOMPARE(static_cast<std::int32_t>(qtItem.x()), kTargetLatitudeDegE7);
  QCOMPARE(static_cast<std::int32_t>(qtItem.y()), kTargetLongitudeDegE7);
  QCOMPARE(static_cast<float>(qtItem.z()), 32.75F);
  QCOMPARE(static_cast<std::uint32_t>(qtItem.missionType()), 0U);

  native_uav::GotoLocationRequest uavRequest;
  fillGotoLocationRequest(uavRequest, kTarget);
  QVERIFY(uavRequest.has_item());
  verifyNativeGotoItem(uavRequest.item());

  native_usv::GotoLocationRequest usvRequest;
  fillGotoLocationRequest(usvRequest, kTarget);
  QVERIFY(usvRequest.has_item());
  verifyNativeGotoItem(usvRequest.item());
}

QTEST_GUILESS_MAIN(VehicleCommandRequestsTests)
#include "VehicleCommandRequestsTests.moc"
