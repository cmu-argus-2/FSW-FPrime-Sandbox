// ======================================================================
// \title  AdcsManagerTester.cpp
// \brief  Unit test harness for the AdcsManager component.
// ======================================================================

#include "AdcsManagerTester.hpp"

#include "Os/RawTime.hpp"
#include "Os/Task.hpp"

namespace project {

// This project builds as C++14, where a `static constexpr` member that is
// bound to a reference -- which is exactly what the gtest EXPECT_/ASSERT_
// macros do with their arguments -- is odr-used and therefore needs an
// out-of-line definition. Without these the tests fail to link.
constexpr FwSizeType AdcsManagerTester::MAX_HISTORY_SIZE;
constexpr U32 AdcsManagerTester::MAG_SCRIPT_LENGTH;
constexpr U32 AdcsManagerTester::COILS;

namespace {

// An angular rate inside the stable bound (0.54 rad/s) but above the
// detumbled one (0.087 rad/s), so a run starting in TUMBLING moves to STABLE
// and control stays on.
const project::ImuVector STABLE_RATE(0.1F, -0.2F, 0.2F);  // 0.3 rad/s

// How late a wait may end on the test host: the delay rounds up to whole
// milliseconds, and a busy host (a CI runner, a build in progress) can wake
// the test late. Still small enough that a run within it ends before the
// next 1 s tick, and a B-dot sample within it stays inside its 80 ms slot.
constexpr U32 SCHEDULING_SLACK_US = 40000;

// Faster than the B-dot very-fast-tumbling bound (2.62 rad/s).
const project::ImuVector VERY_FAST_RATE(2.0F, 2.0F, 2.0F);  // 3.46 rad/s

const F32 NO_THROTTLE[AdcsLogic::COIL_COUNT] = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F};
const bool ALL_COILS[AdcsLogic::COIL_COUNT] = {true, true, true, true, true, true};
const bool MISSING_XM[AdcsLogic::COIL_COUNT] = {true, false, true, true, true, true};

project::CoilThrottles toTlm(const F32 throttle[AdcsLogic::COIL_COUNT]) {
    project::CoilThrottles out;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        out[coil] = throttle[coil];
    }
    return out;
}

project::CoilAvailability toTlm(const bool available[AdcsLogic::COIL_COUNT]) {
    project::CoilAvailability out;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        out[coil] = available[coil];
    }
    return out;
}

}  // namespace

AdcsManagerTester::AdcsManagerTester()
    : AdcsManagerGTestBase("AdcsManagerTester", MAX_HISTORY_SIZE),
      component("AdcsManager"),
      m_gyroValue(STABLE_RATE),
      m_range(project::GyroRange::DPS_500),
      m_lastRangeSet(project::GyroRange::DPS_500) {
    this->initComponents();
    this->connectPorts();
    // A field near 45 uT that drifts a little from read to read, so the
    // B-dot command is non-zero and depends on every sample.
    for (U32 k = 0; k < MAG_SCRIPT_LENGTH; k++) {
        const F32 d = static_cast<F32>(k);
        this->m_magScript[k] = project::ImuVector(20.0F + 0.5F * d, -30.0F - 0.3F * d, 25.0F + 0.2F * d);
    }
}

AdcsManagerTester::~AdcsManagerTester() {
    // Free the message queue initComponents() allocated. macOS does not
    // detect this leak; the Linux CI runner does.
    this->component.deinit();
}

// ----------------------------------------------------------------------
// Test cases
// ----------------------------------------------------------------------

void AdcsManagerTester::testStartupDoesNothing() {
    this->setState(project::SatelliteState::STARTUP);

    this->runOnce();

    EXPECT_EQ(this->m_bootCalls, 1U);
    EXPECT_EQ(this->m_magReads, 0U);
    EXPECT_EQ(this->m_gyroReads, 0U);
    EXPECT_EQ(this->m_rangeGets, 0U);
    for (U32 coil = 0; coil < COILS; coil++) {
        EXPECT_EQ(this->m_coilCalls[coil], 0U) << "coil " << coil;
    }
    ASSERT_TLM_SIZE(0);
    ASSERT_EVENTS_SIZE(0);
}

void AdcsManagerTester::testBdotCycle() {
    const U32 elapsed = this->runOnce();

    // One snapshot read, then six samples; one gyroscope read.
    EXPECT_EQ(this->m_bootCalls, 1U);
    EXPECT_EQ(this->m_magReads, 7U);
    EXPECT_EQ(this->m_gyroReads, 1U);

    // DETUMBLING wants 2000 deg/s; the part held 500, so it was changed.
    EXPECT_EQ(this->m_rangeGets, 1U);
    ASSERT_EQ(this->m_rangeSets, 1U);
    EXPECT_EQ(this->m_lastRangeSet, project::GyroRange::DPS_2000);

    // Five 80 ms gaps and 500 ms with the coils on, inside the run budget.
    EXPECT_GE(elapsed, 5U * AdcsManager::MAG_SAMPLE_INTERVAL_US + AdcsManager::BDOT_COILS_ON_US);
    EXPECT_LT(elapsed, AdcsManager::RUN_BUDGET_US + SCHEDULING_SLACK_US);

    // The six samples sit on an 80 ms grid from the first: no gap is short,
    // and the spacing does not grow with each read.
    ASSERT_EQ(this->m_magReadTimes.size(), 7U);
    for (U32 k = 2; k < 7; k++) {
        const U32 offset = this->usBetween(this->m_magReadTimes[1], this->m_magReadTimes[k]);
        EXPECT_GE(offset, (k - 1) * AdcsManager::MAG_SAMPLE_INTERVAL_US) << "sample " << k - 1;
        EXPECT_LT(offset, (k - 1) * AdcsManager::MAG_SAMPLE_INTERVAL_US + SCHEDULING_SLACK_US) << "sample " << k - 1;
    }

    ASSERT_EVENTS_ModeChanged_SIZE(1);
    ASSERT_EVENTS_ModeChanged(0, project::AdcsMode::TUMBLING, project::AdcsMode::STABLE);

    // The command is the B-dot law over the six samples (reads 1-6).
    AdcsLogic::Vec3 samples[AdcsLogic::BDOT_SAMPLES];
    for (U32 k = 0; k < AdcsLogic::BDOT_SAMPLES; k++) {
        samples[k] = this->scriptedFieldT(k + 1);
    }
    const AdcsLogic::Vec3 u = AdcsLogic::bdot(samples, 0.08F);
    ASSERT_TLM_Dipole_SIZE(1);
    ASSERT_TLM_Dipole(0, project::AdcsDipole({u.x, u.y, u.z}));
    EXPECT_GT(AdcsLogic::norm(u), 0.0F);

    // The run's field is the last sample, and the allocation uses it.
    const AdcsLogic::Vec3 last = this->scriptedFieldT(6);

    // Every coil answered, so the command is spread over all six; each coil
    // got its share while on, then 0.
    F32 expected[AdcsLogic::COIL_COUNT];
    AdcsLogic::allocate(u, last, ALL_COILS, expected);
    ASSERT_TLM_Throttles_SIZE(1);
    ASSERT_TLM_Throttles(0, toTlm(expected));
    ASSERT_TLM_CoilsAvailable(0, toTlm(ALL_COILS));
    for (U32 coil = 0; coil < COILS; coil++) {
        EXPECT_FLOAT_EQ(this->m_coilLargest[coil], expected[coil]) << "coil " << coil;
        EXPECT_EQ(this->m_coilLast[coil], 0.0F) << "coil " << coil;
        // The probe, the command and the switch-off
        EXPECT_EQ(this->m_coilCalls[coil], 3U) << "coil " << coil;
    }
    EXPECT_GT(AdcsLogic::norm({expected[0], expected[2], expected[4]}), 0.0F);

    ASSERT_TLM_Mag(0, project::ImuVector(last.x, last.y, last.z));
    ASSERT_TLM_MagStatus(0, project::AdcsSensorStatus::OK);
    ASSERT_TLM_Gyro(0, STABLE_RATE);
    ASSERT_TLM_GyroStatus(0, project::AdcsSensorStatus::OK);
    ASSERT_TLM_SatState(0, project::SatelliteState::DETUMBLING);
    ASSERT_TLM_Controller(0, project::AdcsController::BDOT);
    ASSERT_TLM_Mode(0, project::AdcsMode::STABLE);
    ASSERT_TLM_CycleTimeUs_SIZE(1);
    EXPECT_GE(this->tlmHistory_CycleTimeUs->at(0).arg, 5U * AdcsManager::MAG_SAMPLE_INTERVAL_US);
}

void AdcsManagerTester::testNominalKeepsMatchingRange() {
    this->setState(project::SatelliteState::NOMINAL);
    this->m_range = project::GyroRange::DPS_125;

    this->runOnce();

    EXPECT_EQ(this->m_rangeGets, 1U);
    EXPECT_EQ(this->m_rangeSets, 0U);
}

void AdcsManagerTester::testBcrossCycle() {
    this->setController(project::AdcsController::BCROSS);
    ASSERT_EVENTS_ControllerSet_SIZE(1);
    ASSERT_EVENTS_ControllerSet(0, project::AdcsController::BCROSS);
    this->clearHistory();

    const U32 elapsed = this->runOnce();

    // The cycle fills the run budget and no more, re-reading the gyroscope
    // every 50 ms: the snapshot read plus at most 19 more.
    EXPECT_GE(elapsed, AdcsManager::RUN_BUDGET_US - AdcsManager::BCROSS_STEP_US);
    EXPECT_LT(elapsed, AdcsManager::RUN_BUDGET_US + SCHEDULING_SLACK_US);
    EXPECT_GE(this->m_gyroReads, 10U);
    EXPECT_LE(this->m_gyroReads, 1U + AdcsManager::RUN_BUDGET_US / AdcsManager::BCROSS_STEP_US);
    EXPECT_EQ(this->m_magReads, 1U);

    // The command uses the snapshot field and the latest rate.
    const AdcsLogic::Vec3 field = this->scriptedFieldT(0);
    const AdcsLogic::Vec3 u = AdcsLogic::bcross(field, {STABLE_RATE.get_x(), STABLE_RATE.get_y(), STABLE_RATE.get_z()});
    ASSERT_TLM_Dipole_SIZE(1);
    ASSERT_TLM_Dipole(0, project::AdcsDipole({u.x, u.y, u.z}));
    ASSERT_TLM_Controller(0, project::AdcsController::BCROSS);

    // Each coil was updated every step and switched off at the end.
    F32 expected[AdcsLogic::COIL_COUNT];
    AdcsLogic::allocate(u, field, ALL_COILS, expected);
    ASSERT_TLM_Throttles(0, toTlm(expected));
    for (U32 coil = 0; coil < COILS; coil++) {
        EXPECT_EQ(this->m_coilCalls[coil], this->m_gyroReads - 1U + 2U) << "coil " << coil;
        EXPECT_FLOAT_EQ(this->m_coilLargest[coil], expected[coil]) << "coil " << coil;
        EXPECT_EQ(this->m_coilLast[coil], 0.0F) << "coil " << coil;
    }
}

void AdcsManagerTester::testLowPowerSkipsSensing() {
    this->setState(project::SatelliteState::LOW_POWER);

    const U32 elapsed = this->runOnce();

    EXPECT_EQ(this->m_magReads, 0U);
    EXPECT_EQ(this->m_gyroReads, 0U);
    EXPECT_EQ(this->m_rangeGets, 0U);
    EXPECT_LT(elapsed, AdcsManager::BDOT_COILS_ON_US);

    ASSERT_TLM_Dipole(0, project::AdcsDipole({0.0F, 0.0F, 0.0F}));
    ASSERT_TLM_Throttles(0, project::CoilThrottles(NO_THROTTLE));
    ASSERT_TLM_SatState(0, project::SatelliteState::LOW_POWER);
    ASSERT_TLM_Gyro_SIZE(0);
    ASSERT_TLM_Mag_SIZE(0);
    for (U32 coil = 0; coil < COILS; coil++) {
        EXPECT_EQ(this->m_coilLargest[coil], 0.0F) << "coil " << coil;
    }
}

void AdcsManagerTester::testVeryFastTumblingStopsControl() {
    this->m_gyroValue = VERY_FAST_RATE;

    const U32 elapsed = this->runOnce();

    // The snapshot only: no control cycle.
    EXPECT_EQ(this->m_magReads, 1U);
    EXPECT_LT(elapsed, AdcsManager::BDOT_COILS_ON_US);
    ASSERT_EVENTS_ModeChanged(0, project::AdcsMode::TUMBLING, project::AdcsMode::VF_TUMBLING);
    ASSERT_TLM_Dipole(0, project::AdcsDipole({0.0F, 0.0F, 0.0F}));
}

void AdcsManagerTester::testFailedMagnetometerStopsBdot() {
    this->m_magFails = true;

    const U32 elapsed = this->runOnce();

    // Every sample was still attempted, and the cycle kept its timing.
    EXPECT_EQ(this->m_magReads, 7U);
    EXPECT_GE(elapsed, 5U * AdcsManager::MAG_SAMPLE_INTERVAL_US + AdcsManager::BDOT_COILS_ON_US);
    ASSERT_TLM_MagStatus(0, project::AdcsSensorStatus::MAG_FAIL);
    ASSERT_TLM_Dipole(0, project::AdcsDipole({0.0F, 0.0F, 0.0F}));
}

void AdcsManagerTester::testFailedGyroscopeForcesStable() {
    this->m_gyroFails = true;

    this->runOnce();

    ASSERT_TLM_GyroStatus(0, project::AdcsSensorStatus::GYRO_FAIL);
    ASSERT_TLM_Mode(0, project::AdcsMode::STABLE);
    // B-dot uses only the magnetometer, so it still ran.
    EXPECT_EQ(this->m_magReads, 7U);
}

void AdcsManagerTester::testImuBootRetried() {
    // LOW_POWER keeps each run short; the boot happens before the state is
    // looked at.
    this->setState(project::SatelliteState::LOW_POWER);
    this->m_bootResult = Fw::Success::FAILURE;

    this->runOnce();
    this->runOnce();
    EXPECT_EQ(this->m_bootCalls, 2U);

    this->m_bootResult = Fw::Success::SUCCESS;
    this->runOnce();
    this->runOnce();
    EXPECT_EQ(this->m_bootCalls, 3U);
}

void AdcsManagerTester::testMissingCoilLeftOut() {
    this->m_coilPresent[1] = false;  // XM

    this->runOnce();

    const bool available[AdcsLogic::COIL_COUNT] = {true, false, true, true, true, true};
    AdcsLogic::Vec3 samples[AdcsLogic::BDOT_SAMPLES];
    for (U32 k = 0; k < AdcsLogic::BDOT_SAMPLES; k++) {
        samples[k] = this->scriptedFieldT(k + 1);
    }
    const AdcsLogic::Vec3 u = AdcsLogic::bdot(samples, 0.08F);
    F32 expected[AdcsLogic::COIL_COUNT];
    AdcsLogic::allocate(u, this->scriptedFieldT(6), available, expected);

    // XP carries the whole X share, and XM was only tried
    ASSERT_TLM_CoilsAvailable(0, toTlm(available));
    ASSERT_TLM_Throttles(0, toTlm(expected));
    EXPECT_EQ(expected[1], 0.0F);
    EXPECT_EQ(this->m_coilCalls[1], 1U);
    EXPECT_FLOAT_EQ(this->m_coilLargest[0], expected[0]);

    // Not tried again on the next run: probes come every 10 runs
    // (testCoilDropsOutAndRecovers checks the 10th)
    this->runOnce();
    EXPECT_EQ(this->m_coilCalls[1], 1U);
}

void AdcsManagerTester::testMissingCoilRetriedEveryTenRuns() {
    // XM never answers at first. B-dot runs, with control on throughout.
    this->m_coilPresent[1] = false;
    this->runOnce();
    EXPECT_EQ(this->m_coilCalls[1], 1U);  // the probe

    // Runs 2-10: not tried, even once it answers again from run 5
    for (U32 run = 2; run <= AdcsManager::COIL_PROBE_INTERVAL_RUNS; run++) {
        if (run == 5) {
            this->m_coilPresent[1] = true;
        }
        this->clearHistory();
        this->runOnce();
        ASSERT_TLM_CoilsAvailable(0, toTlm(MISSING_XM));
    }
    EXPECT_EQ(this->m_coilCalls[1], 1U);

    // Run 11's probe brings it back, and it is commanded in that same run
    this->clearHistory();
    this->runOnce();
    ASSERT_TLM_CoilsAvailable(0, toTlm(ALL_COILS));
    EXPECT_EQ(this->m_coilCalls[1], 4U);  // the probe, the command, the switch-off
}

void AdcsManagerTester::testFailedZeroIsRetried() {
    this->runOnce();
    ASSERT_NE(this->m_coilLargest[0], 0.0F);

    // Run 2: XP takes its command, but the switch-off at the end fails, so
    // it is left driving and marked unavailable
    this->m_coilFailZeros[0] = 1;
    this->clearHistory();
    this->runOnce();
    EXPECT_NE(this->m_coilLast[0], 0.0F);
    const bool withoutXp[AdcsLogic::COIL_COUNT] = {false, true, true, true, true, true};
    ASSERT_TLM_CoilsAvailable(0, toTlm(withoutXp));

    // Run 3: no probe is due, but XP may still be driving, so the first
    // command of the run sends it a zero; that gets through, and XP is back
    const U32 before = this->m_coilCalls[0];
    this->clearHistory();
    this->runOnce();
    EXPECT_GT(this->m_coilCalls[0], before);
    EXPECT_EQ(this->m_coilLast[0], 0.0F);
    ASSERT_TLM_CoilsAvailable(0, toTlm(ALL_COILS));
}

void AdcsManagerTester::testSlowProbeSkipsBdot() {
    // Every coil absent, each taking 120 ms to fail: the probe uses more
    // than the 550 ms the six samples can start within
    for (U32 coil = 0; coil < COILS; coil++) {
        this->m_coilPresent[coil] = false;
    }
    this->m_absentCoilDelayUs = 120000;

    const U32 elapsed = this->runOnce();

    // The cycle was skipped and the run still ended inside its budget
    EXPECT_EQ(this->m_magReads, 1U);  // the snapshot only
    EXPECT_LT(elapsed, AdcsManager::RUN_BUDGET_US + SCHEDULING_SLACK_US);
    ASSERT_TLM_Dipole(0, project::AdcsDipole({0.0F, 0.0F, 0.0F}));
    ASSERT_TLM_Mode(0, project::AdcsMode::STABLE);
}

void AdcsManagerTester::testLowPowerCutsCoilPower() {
    this->setState(project::SatelliteState::LOW_POWER);
    this->runOnce();

    // No coil had answered yet, so nothing to zero: the drivers are told,
    // then the supply is cut
    EXPECT_EQ(this->m_coilSequence, "ffffffL");
    ASSERT_TLM_CoilsPowered(0, false);
    ASSERT_EVENTS_CoilPowerSwitched_SIZE(1);
    ASSERT_EVENTS_CoilPowerSwitched(0, false);

    // Staying in LOW_POWER switches nothing
    this->m_coilSequence.clear();
    this->clearHistory();
    this->runOnce();
    EXPECT_EQ(this->m_coilSequence, "");

    // Back to detumbling: the supply comes on, then the drivers are told,
    // then every coil is tried at once and commanded
    this->setState(project::SatelliteState::DETUMBLING);
    this->m_coilSequence.clear();
    this->runOnce();
    ASSERT_GE(this->m_coilSequence.size(), 13U);
    EXPECT_EQ(this->m_coilSequence.substr(0, 7), "Hnnnnnn");
    EXPECT_EQ(this->m_coilSequence.substr(7, 6), "cccccc");
    ASSERT_TLM_CoilsPowered(0, true);
    ASSERT_TLM_CoilsAvailable(0, toTlm(ALL_COILS));
    ASSERT_EVENTS_CoilPowerSwitched(0, true);
}

void AdcsManagerTester::testControlOffCutsCoilPower() {
    // A B-dot run with every coil answering; the supply was already on
    this->runOnce();
    EXPECT_EQ(this->m_coilSequence.find_first_of("HL"), std::string::npos);
    ASSERT_TLM_CoilsPowered(0, true);

    // A fast spin moves STABLE to TUMBLING, with control still on, and the
    // next run to VF_TUMBLING, which turns control off: zero every coil,
    // tell the drivers, then cut the supply
    this->m_gyroValue = VERY_FAST_RATE;
    this->runOnce();
    this->m_coilSequence.clear();
    this->clearHistory();
    this->runOnce();
    ASSERT_TLM_Mode(0, project::AdcsMode::VF_TUMBLING);
    EXPECT_EQ(this->m_coilSequence, "ccccccffffffL");
    for (U32 coil = 0; coil < COILS; coil++) {
        EXPECT_EQ(this->m_coilLast[coil], 0.0F) << "coil " << coil;
    }
    const bool none[AdcsLogic::COIL_COUNT] = {false, false, false, false, false, false};
    ASSERT_TLM_CoilsAvailable(0, toTlm(none));
    ASSERT_TLM_CoilsPowered(0, false);
}

// ----------------------------------------------------------------------
// Fake IMU
// ----------------------------------------------------------------------

Fw::Success AdcsManagerTester::from_imuBoot_handler(FwIndexType portNum) {
    this->m_bootCalls++;
    return this->m_bootResult;
}

Fw::Success AdcsManagerTester::from_imuReadGyro_handler(FwIndexType portNum, project::ImuVector& sample) {
    this->m_gyroReads++;
    if (this->m_gyroFails) {
        return Fw::Success::FAILURE;
    }
    sample = this->m_gyroValue;
    return Fw::Success::SUCCESS;
}

Fw::Success AdcsManagerTester::from_imuReadMag_handler(FwIndexType portNum, project::ImuVector& sample) {
    Os::RawTime now;
    (void)now.now();
    this->m_magReadTimes.push_back(now);
    const U32 index = (this->m_magReads < MAG_SCRIPT_LENGTH) ? this->m_magReads : MAG_SCRIPT_LENGTH - 1;
    this->m_magReads++;
    if (this->m_magFails) {
        return Fw::Success::FAILURE;
    }
    sample = this->m_magScript[index];
    return Fw::Success::SUCCESS;
}

Fw::Success AdcsManagerTester::from_imuGetGyroRange_handler(FwIndexType portNum, project::GyroRange& range) {
    this->m_rangeGets++;
    range = this->m_range;
    return Fw::Success::SUCCESS;
}

Fw::Success AdcsManagerTester::from_imuSetGyroRange_handler(FwIndexType portNum, const project::GyroRange& range) {
    this->m_rangeSets++;
    this->m_lastRangeSet = range;
    this->m_range = range;
    return Fw::Success::SUCCESS;
}

// ----------------------------------------------------------------------
// Fake coil drivers
// ----------------------------------------------------------------------

Drv::I2cStatus AdcsManagerTester::from_coilThrottle_handler(FwIndexType portNum, F32 value) {
    EXPECT_LT(portNum, static_cast<FwIndexType>(COILS));
    const U32 coil = static_cast<U32>(portNum);
    this->m_coilCalls[coil]++;
    this->m_coilSequence += 'c';
    if (!this->m_coilPresent[coil]) {
        if (this->m_absentCoilDelayUs > 0) {
            (void)Os::Task::delay(Fw::TimeInterval(0, this->m_absentCoilDelayUs));
        }
        return Drv::I2cStatus::I2C_ADDRESS_ERR;
    }
    if (value == 0.0F && this->m_coilFailZeros[coil] > 0) {
        this->m_coilFailZeros[coil]--;
        return Drv::I2cStatus::I2C_ADDRESS_ERR;
    }
    this->m_coilLast[coil] = value;
    if (value * value > this->m_coilLargest[coil] * this->m_coilLargest[coil]) {
        this->m_coilLargest[coil] = value;
    }
    return Drv::I2cStatus::I2C_OK;
}

Drv::GpioStatus AdcsManagerTester::from_coilPower_handler(FwIndexType portNum, const Fw::Logic& state) {
    this->m_coilSequence += (state == Fw::Logic::HIGH) ? 'H' : 'L';
    return Drv::GpioStatus::OP_OK;
}

void AdcsManagerTester::from_coilPowerState_handler(FwIndexType portNum, bool powered) {
    this->m_coilSequence += powered ? 'n' : 'f';
}

// ----------------------------------------------------------------------
// Helpers
// ----------------------------------------------------------------------

U32 AdcsManagerTester::runOnce() {
    Os::RawTime start;
    (void)start.now();
    this->invoke_to_run(0, 0);
    EXPECT_EQ(this->component.doDispatch(), Fw::QueuedComponentBase::MSG_DISPATCH_OK);
    Os::RawTime end;
    (void)end.now();
    U32 elapsed = 0;
    (void)end.getDiffUsec(start, elapsed);
    return elapsed;
}

void AdcsManagerTester::setState(project::SatelliteState::T state) {
    this->sendCmd_SET_SATELLITE_STATE(0, 0, state);
    EXPECT_EQ(this->component.doDispatch(), Fw::QueuedComponentBase::MSG_DISPATCH_OK);
    ASSERT_CMD_RESPONSE_SIZE(1);
    ASSERT_CMD_RESPONSE(0, AdcsManager::OPCODE_SET_SATELLITE_STATE, 0, Fw::CmdResponse::OK);
    ASSERT_EVENTS_SatelliteStateSet(0, state);
    this->clearHistory();
}

void AdcsManagerTester::setController(project::AdcsController::T controller) {
    this->sendCmd_SET_CONTROLLER(0, 0, controller);
    EXPECT_EQ(this->component.doDispatch(), Fw::QueuedComponentBase::MSG_DISPATCH_OK);
    ASSERT_CMD_RESPONSE_SIZE(1);
    ASSERT_CMD_RESPONSE(0, AdcsManager::OPCODE_SET_CONTROLLER, 0, Fw::CmdResponse::OK);
}

U32 AdcsManagerTester::usBetween(const Os::RawTime& earlier, const Os::RawTime& later) {
    U32 us = 0;
    (void)later.getDiffUsec(earlier, us);
    return us;
}

AdcsLogic::Vec3 AdcsManagerTester::scriptedFieldT(U32 index) const {
    const project::ImuVector& ut = this->m_magScript[index];
    return {ut.get_x() * 1.0e-6F, ut.get_y() * 1.0e-6F, ut.get_z() * 1.0e-6F};
}

}  // namespace project
