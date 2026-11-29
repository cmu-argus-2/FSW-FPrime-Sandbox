#include <gtest/gtest.h>

#include <limits>

#include "project/Drivers/DRV8235/DRV8235Math.hpp"

using namespace project::DRV8235Math;

TEST(DRV8235Math, VoltageScalesAndTruncates) {
    // 167.33 mV per count. These match int(code * 0.16733 * 1000) in Python
    // for every code 0..255.
    EXPECT_EQ(voltageMillivolts(0, false), 0);
    EXPECT_EQ(voltageMillivolts(1, false), 167);
    EXPECT_EQ(voltageMillivolts(24, false), 4015);
    EXPECT_EQ(voltageMillivolts(255, false), 42669);
}

TEST(DRV8235Math, CurrentScalesAndTruncates) {
    // 14.51 mA per count; matches int(code * 0.01451 * 1000) for 0..255.
    EXPECT_EQ(currentMilliamps(0, false), 0);
    EXPECT_EQ(currentMilliamps(1, false), 14);
    EXPECT_EQ(currentMilliamps(64, false), 928);
    EXPECT_EQ(currentMilliamps(255, false), 3700);
}

TEST(DRV8235Math, ReverseNegatesBoth) {
    EXPECT_EQ(voltageMillivolts(24, true), -4015);
    EXPECT_EQ(currentMilliamps(64, true), -928);
    EXPECT_EQ(voltageMillivolts(0, true), 0);
}

TEST(DRV8235Math, OnlyBridgeReverseIsReverse) {
    EXPECT_TRUE(isReverse(BRIDGE_REVERSE));
    EXPECT_TRUE(isReverse(0xFD));  // Other CONFIG4 bits do not matter
    EXPECT_FALSE(isReverse(BRIDGE_COAST));
    EXPECT_FALSE(isReverse(BRIDGE_FORWARD));
    EXPECT_FALSE(isReverse(BRIDGE_BRAKE));
}

TEST(DRV8235Math, ApplyFieldKeepsOtherBits) {
    EXPECT_EQ(applyField(0xF3, {CONFIG4, 0x03, 0x00}), 0xF0);
    EXPECT_EQ(applyField(0x3F, {RC_CTRL2, 0xC0, 0x80}), 0xBF);
    EXPECT_EQ(applyField(0x5A, {RC_CTRL3, 0xFF, 41}), 41);
    // Value bits outside the mask are ignored
    EXPECT_EQ(applyField(0x00, {CONFIG0, 0x80, 0xFF}), 0x80);
}

TEST(DRV8235Math, InitSequenceMatchesPython) {
    ASSERT_EQ(INIT_STEPS, 10U);
    // Bridge setup comes first and output enable comes last but one, so the
    // outputs only turn on once the chip is coasting at 0 V.
    EXPECT_EQ(INIT_SEQUENCE[0].reg, CONFIG4);
    EXPECT_EQ(INIT_SEQUENCE[4].reg, REG_CTRL1);
    EXPECT_EQ(INIT_SEQUENCE[4].value, 0);
    EXPECT_EQ(INIT_SEQUENCE[8].reg, CONFIG0);
    EXPECT_EQ(INIT_SEQUENCE[8].mask, 0x80);
    EXPECT_EQ(INIT_SEQUENCE[9].mask, 0x02);
}

TEST(DRV8235Math, ThrottleScalesToSixVoltCoilLimit) {
    // Full throttle is 6.0 V of the chip's 42.67 V: trunc(0.1406 * 255) = 35
    const Drive full = driveFromThrottle(1.0F);
    EXPECT_EQ(full.vset, 35);
    EXPECT_EQ(full.bridge, BRIDGE_FORWARD);

    const Drive half = driveFromThrottle(0.5F);
    EXPECT_EQ(half.vset, 17);
    EXPECT_EQ(half.bridge, BRIDGE_FORWARD);
}

TEST(DRV8235Math, NegativeThrottleDrivesReverseWithMagnitude) {
    // The code is the magnitude; the bridge carries the sign
    const Drive drive = driveFromThrottle(-1.0F);
    EXPECT_EQ(drive.vset, 35);
    EXPECT_EQ(drive.bridge, BRIDGE_REVERSE);
}

TEST(DRV8235Math, SmallOrZeroThrottleBrakes) {
    EXPECT_EQ(driveFromThrottle(0.0F).bridge, BRIDGE_BRAKE);
    // 0.027 * 35.86 = 0.97, which truncates to 0
    EXPECT_EQ(driveFromThrottle(0.027F).bridge, BRIDGE_BRAKE);
    EXPECT_EQ(driveFromThrottle(0.027F).vset, 0);
}

TEST(DRV8235Math, ThrottleClamps) {
    EXPECT_EQ(driveFromThrottle(5.0F).vset, 35);
    EXPECT_EQ(driveFromThrottle(-5.0F).vset, 35);
    EXPECT_EQ(driveFromThrottle(-5.0F).bridge, BRIDGE_REVERSE);
}

TEST(DRV8235Math, FirstCodeStep) {
    // 1 / 35.86 = 0.0279: just below brakes, just above drives code 1
    EXPECT_EQ(driveFromThrottle(0.0278F).bridge, BRIDGE_BRAKE);
    EXPECT_EQ(driveFromThrottle(0.0280F).vset, 1);
    EXPECT_EQ(driveFromThrottle(-0.0280F).bridge, BRIDGE_REVERSE);
}

TEST(DRV8235Math, NanThrottleBrakes) {
    const Drive drive = driveFromThrottle(std::numeric_limits<float>::quiet_NaN());
    EXPECT_EQ(drive.vset, 0);
    EXPECT_EQ(drive.bridge, BRIDGE_BRAKE);
}
