// ======================================================================
// \title  AdcsManager.cpp
// \brief  ADCS task: detumbling with the B-dot or B-cross control law.
// ======================================================================

#include "project/Tasks/AdcsManager/AdcsManager.hpp"

#include <limits>

#include "Os/Task.hpp"

#ifdef __ZEPHYR__
#include <zephyr/kernel.h>
#include <zephyr/sys/mem_stats.h>
// Defined in Zephyr's common libc (lib/libc/common/source/stdlib/malloc.c),
// declared in a header that is not on the application include path.
extern "C" int malloc_runtime_stats_get(struct sys_memory_stats* stats);

namespace {
// Smallest unused stack among the F Prime task threads. Only stacks of the
// task size are counted, so the tiny idle and ISR stacks don't dominate.
void minTaskStackCallback(const struct k_thread* thread, void* userData) {
    if (thread->stack_info.size != CONFIG_DYNAMIC_THREAD_STACK_SIZE) {
        return;
    }
    size_t unused = 0;
    if (k_thread_stack_space_get(thread, &unused) == 0) {
        size_t* minUnused = static_cast<size_t*>(userData);
        if (unused < *minUnused) {
            *minUnused = unused;
        }
    }
}

// Adds a thread's deepest stack use since boot to the running total.
void stackPeakSumCallback(const struct k_thread* thread, void* userData) {
    size_t unused = 0;
    if (k_thread_stack_space_get(thread, &unused) == 0) {
        *static_cast<size_t*>(userData) += thread->stack_info.size - unused;
    }
}
}  // namespace
#endif

namespace project {

// This project builds as C++14, where a `static constexpr` member that is
// bound to a reference anywhere (the gtest macros do this) needs an
// out-of-line definition, or the link fails.
constexpr U32 AdcsManager::RUN_BUDGET_US;
constexpr U32 AdcsManager::MAG_SAMPLE_INTERVAL_US;
constexpr U32 AdcsManager::BDOT_COILS_ON_US;
constexpr U32 AdcsManager::BCROSS_STEP_US;
constexpr U32 AdcsManager::COIL_PROBE_INTERVAL_RUNS;
constexpr U32 AdcsManager::COIL_POWER_UP_US;

namespace {

// Magnetometer calibration: hard-iron bias in T and per-axis scale. No
// calibration yet, so no correction.
constexpr AdcsLogic::Vec3 MAG_BIAS_T = {0.0F, 0.0F, 0.0F};
constexpr AdcsLogic::Vec3 MAG_SCALE = {1.0F, 1.0F, 1.0F};

// B-dot sample spacing in seconds, as the control law takes it.
constexpr F32 MAG_SAMPLE_INTERVAL_S = static_cast<F32>(AdcsManager::MAG_SAMPLE_INTERVAL_US) / 1.0e6F;

constexpr F32 NO_THROTTLE[AdcsLogic::COIL_COUNT] = {0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F};

AdcsLogic::Vec3 toVec3(const project::ImuVector& v) {
    return {v.get_x(), v.get_y(), v.get_z()};
}

project::ImuVector toImuVector(const AdcsLogic::Vec3& v) {
    return project::ImuVector(v.x, v.y, v.z);
}

project::AdcsSensorStatus toTlm(AdcsLogic::Status status) {
    return static_cast<project::AdcsSensorStatus::T>(status);
}

project::AdcsMode toTlm(AdcsLogic::Mode mode) {
    return static_cast<project::AdcsMode::T>(mode);
}

}  // namespace

// ----------------------------------------------------------------------
// Construction
// ----------------------------------------------------------------------

AdcsManager::AdcsManager(const char* const compName)
    : AdcsManagerComponentBase(compName),
      // Without a state manager there is no STARTUP to leave, so the task
      // starts out detumbling with the default control law.
      m_satState(project::SatelliteState::DETUMBLING),
      m_controller(AdcsLogic::Controller::BDOT),
      m_mode(AdcsLogic::Mode::TUMBLING),
      m_imuBooted(false),
      m_gyro(AdcsLogic::ZERO),
      m_gyroStatus(AdcsLogic::Status::OK),
      m_mag(AdcsLogic::ZERO),
      m_magStatus(AdcsLogic::Status::OK),
      m_dipole(AdcsLogic::ZERO),
      m_throttle{},
      m_coilAvailable{},
      m_coilMaybeOn{},
      m_runsUntilProbe(0),
      m_coilsPowered(true) {}

AdcsManager::~AdcsManager() {}

// ----------------------------------------------------------------------
// Handlers
// ----------------------------------------------------------------------

void AdcsManager::run_handler(FwIndexType portNum, U32 context) {
    Os::RawTime runStart;
    (void)runStart.now();

    // The IMU is booted here rather than at startup so that a part that did
    // not answer is tried again on the next run.
    if (!this->m_imuBooted) {
        this->m_imuBooted = (this->imuBoot_out(0) == Fw::Success::SUCCESS);
    }

    if (this->m_satState == project::SatelliteState::STARTUP) {
        return;
    }

    if (this->m_satState == project::SatelliteState::LOW_POWER) {
        this->stopControl();
        this->setCoilPower(false);
        this->publish(false, runStart);
        return;
    }

    // Sensor snapshot: magnetometer first, then gyroscope.
    this->m_magStatus = this->readMag(this->m_mag);
    this->m_gyroStatus = this->readGyro(this->m_gyro);

    this->applyGyroRangeForState();
    this->updateMode();

    if (this->m_mode == AdcsLogic::Mode::ACS_OFF || this->m_mode == AdcsLogic::Mode::VF_TUMBLING) {
        this->stopControl();
        this->setCoilPower(false);
    } else {
        this->setCoilPower(true);
        this->probeCoils();
        if (this->m_controller == AdcsLogic::Controller::BDOT) {
            this->bdotCycle(runStart);
        } else {
            this->bcrossCycle(runStart);
        }
    }

    this->publish(true, runStart);
}

void AdcsManager::SET_CONTROLLER_cmdHandler(FwOpcodeType opCode,
                                            U32 cmdSeq,
                                            const project::AdcsController& controller) {
    this->m_controller = static_cast<AdcsLogic::Controller>(controller.e);
    this->log_ACTIVITY_HI_ControllerSet(controller);
    this->cmdResponse_out(opCode, cmdSeq, Fw::CmdResponse::OK);
}

void AdcsManager::SET_SATELLITE_STATE_cmdHandler(FwOpcodeType opCode,
                                                 U32 cmdSeq,
                                                 const project::SatelliteState& state) {
    this->m_satState = state;
    this->log_ACTIVITY_HI_SatelliteStateSet(state);
    this->cmdResponse_out(opCode, cmdSeq, Fw::CmdResponse::OK);
}

// ----------------------------------------------------------------------
// Steps of a run
// ----------------------------------------------------------------------

AdcsLogic::Status AdcsManager::readMag(AdcsLogic::Vec3& field) {
    project::ImuVector raw;
    if (this->imuReadMag_out(0, raw) != Fw::Success::SUCCESS) {
        field = AdcsLogic::ZERO;
        return AdcsLogic::Status::MAG_FAIL;
    }
    return AdcsLogic::correctMag(toVec3(raw), MAG_BIAS_T, MAG_SCALE, field);
}

AdcsLogic::Status AdcsManager::readGyro(AdcsLogic::Vec3& rate) {
    project::ImuVector raw;
    if (this->imuReadGyro_out(0, raw) != Fw::Success::SUCCESS) {
        rate = AdcsLogic::ZERO;
        return AdcsLogic::Status::GYRO_FAIL;
    }
    return AdcsLogic::checkGyro(toVec3(raw), rate);
}

void AdcsManager::applyGyroRangeForState() {
    project::GyroRange wanted;
    if (this->m_satState == project::SatelliteState::DETUMBLING) {
        wanted = project::GyroRange::DPS_2000;
    } else if (this->m_satState == project::SatelliteState::NOMINAL) {
        wanted = project::GyroRange::DPS_125;
    } else {
        return;
    }
    // An IMU that cannot report its range is not written to either; its
    // driver has already reported the failure.
    project::GyroRange current;
    if (this->imuGetGyroRange_out(0, current) == Fw::Success::SUCCESS && current != wanted) {
        (void)this->imuSetGyroRange_out(0, wanted);
    }
}

void AdcsManager::updateMode() {
    const AdcsLogic::Mode next =
        AdcsLogic::nextMode(this->m_mode, this->m_controller, this->m_gyroStatus, this->m_gyro);
    if (next != this->m_mode) {
        this->log_ACTIVITY_HI_ModeChanged(toTlm(this->m_mode), toTlm(next));
        this->m_mode = next;
    }
}

void AdcsManager::bdotCycle(const Os::RawTime& runStart) {
    // The six samples need SAMPLE_SPAN_US. If the run has already used too
    // much of its budget to fit them (a slow coil probe, say), this run's
    // cycle is skipped, coils off, rather than ending late and delaying the
    // next run.
    constexpr U32 SAMPLE_SPAN_US = (AdcsLogic::BDOT_SAMPLES - 1) * MAG_SAMPLE_INTERVAL_US;
    if (elapsedUs(runStart) > RUN_BUDGET_US - SAMPLE_SPAN_US) {
        this->stopControl();
        return;
    }

    // Samples are taken on a fixed grid from the first, so their spacing is
    // the one the derivative assumes, whatever each read takes. Only samples
    // that pass the plausibility check are kept; the control law needs all
    // six.
    Os::RawTime sampleStart;
    (void)sampleStart.now();
    AdcsLogic::Vec3 samples[AdcsLogic::BDOT_SAMPLES];
    U32 good = 0;
    for (U32 k = 0; k < AdcsLogic::BDOT_SAMPLES; k++) {
        sleepUntilUs(sampleStart, k * MAG_SAMPLE_INTERVAL_US);
        AdcsLogic::Vec3 field;
        if (this->readMag(field) == AdcsLogic::Status::OK) {
            samples[good] = field;
            good++;
        }
    }

    // The latest good sample becomes the run's field; with none, the field
    // keeps its last value and is reported failed.
    if (good > 0) {
        this->m_mag = samples[good - 1];
        this->m_magStatus = AdcsLogic::Status::OK;
    } else {
        this->m_magStatus = AdcsLogic::Status::MAG_FAIL;
    }

    if (good == AdcsLogic::BDOT_SAMPLES) {
        this->m_dipole = AdcsLogic::bdot(samples, MAG_SAMPLE_INTERVAL_S);
        this->allocateAndCommand();
    } else {
        this->stopControl();
    }

    // Coils on for BDOT_COILS_ON_US, or until the run budget runs out
    // Compared without adding, so a clock failure (elapsed at its maximum)
    // cannot wrap around
    const U32 coilsOn = elapsedUs(runStart);
    const U32 coilsOff = (coilsOn < RUN_BUDGET_US - BDOT_COILS_ON_US) ? coilsOn + BDOT_COILS_ON_US : RUN_BUDGET_US;
    sleepUntilUs(runStart, coilsOff);
    this->commandCoils(NO_THROTTLE);
}

void AdcsManager::bcrossCycle(const Os::RawTime& runStart) {
    // Step k starts k steps after the run's start, and a step starts only
    // if it can finish within the run budget. The field is the run's
    // snapshot; only the rate is refreshed. The budget check subtracts
    // rather than adds, so a clock failure (elapsed at its maximum) ends
    // the loop instead of wrapping around.
    U32 stepOffset = elapsedUs(runStart);
    while (stepOffset <= RUN_BUDGET_US - BCROSS_STEP_US) {
        sleepUntilUs(runStart, stepOffset);

        this->m_gyroStatus = this->readGyro(this->m_gyro);
        const bool sensorsOk =
            (this->m_gyroStatus == AdcsLogic::Status::OK) && (this->m_magStatus == AdcsLogic::Status::OK);
        this->m_dipole = sensorsOk ? AdcsLogic::bcross(this->m_mag, this->m_gyro) : AdcsLogic::ZERO;
        this->allocateAndCommand();

        stepOffset += BCROSS_STEP_US;
        // A step that overran its slot moves the grid rather than skipping
        // ahead to catch up.
        const U32 now = elapsedUs(runStart);
        if (now > stepOffset) {
            stepOffset = now;
        }
    }
    sleepUntilUs(runStart, stepOffset);
    this->commandCoils(NO_THROTTLE);
}

void AdcsManager::allocateAndCommand() {
    AdcsLogic::allocate(this->m_dipole, this->m_mag, this->m_coilAvailable, this->m_throttle);
    this->commandCoils(this->m_throttle);
}

void AdcsManager::stopControl() {
    this->m_dipole = AdcsLogic::ZERO;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        this->m_throttle[coil] = 0.0F;
    }
    this->commandCoils(NO_THROTTLE);
}

void AdcsManager::probeCoils() {
    if (this->m_runsUntilProbe > 0) {
        this->m_runsUntilProbe--;
        return;
    }
    this->m_runsUntilProbe = COIL_PROBE_INTERVAL_RUNS - 1;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        const FwIndexType port = static_cast<FwIndexType>(coil);
        if (!this->m_coilAvailable[coil] && this->isConnected_coilThrottle_OutputPort(port)) {
            this->m_coilAvailable[coil] = (this->coilThrottle_out(port, 0.0F) == Drv::I2cStatus::I2C_OK);
            if (this->m_coilAvailable[coil]) {
                this->m_coilMaybeOn[coil] = false;
            }
        }
    }
}

void AdcsManager::setCoilPower(bool powered) {
    if (powered == this->m_coilsPowered || !this->isConnected_coilPower_OutputPort(0)) {
        return;
    }

    if (!powered) {
        // Drivers first, so nothing reaches for a chip as it powers down
        this->reportCoilPower(false);
        const Drv::GpioStatus status = this->coilPower_out(0, Fw::Logic::LOW);
        if (status != Drv::GpioStatus::OP_OK) {
            this->reportCoilPower(true);
            this->log_WARNING_HI_CoilPowerFailed(false, status);
            return;
        }
        for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
            this->m_coilAvailable[coil] = false;
            this->m_coilMaybeOn[coil] = false;  // nothing is driven without a supply
        }
    } else {
        const Drv::GpioStatus status = this->coilPower_out(0, Fw::Logic::HIGH);
        if (status != Drv::GpioStatus::OP_OK) {
            this->log_WARNING_HI_CoilPowerFailed(true, status);
            return;
        }
        sleepAtLeastUs(COIL_POWER_UP_US);
        this->reportCoilPower(true);
        this->m_runsUntilProbe = 0;
    }

    this->m_coilsPowered = powered;
    this->log_WARNING_HI_CoilPowerFailed_ThrottleClear();
    this->log_ACTIVITY_LO_CoilPowerSwitched(powered);
}

void AdcsManager::reportCoilPower(bool powered) {
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        const FwIndexType port = static_cast<FwIndexType>(coil);
        if (this->isConnected_coilPowerState_OutputPort(port)) {
            this->coilPowerState_out(port, powered);
        }
    }
}

void AdcsManager::commandCoils(const F32 throttle[AdcsLogic::COIL_COUNT]) {
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        // An unavailable coil is skipped, except for a zero to a coil that
        // may still be driving: a failed command can leave the last throttle
        // in the chip, so the zero is sent until one gets through.
        const bool zeroing = (throttle[coil] == 0.0F);
        if (!this->m_coilAvailable[coil] && !(zeroing && this->m_coilMaybeOn[coil])) {
            continue;
        }
        if (!zeroing) {
            // Even a failed write may have reached the chip
            this->m_coilMaybeOn[coil] = true;
        }
        const FwIndexType port = static_cast<FwIndexType>(coil);
        // The driver has already reported any failure
        const bool answered = (this->coilThrottle_out(port, throttle[coil]) == Drv::I2cStatus::I2C_OK);
        this->m_coilAvailable[coil] = answered;
        if (answered && zeroing) {
            this->m_coilMaybeOn[coil] = false;
        }
    }
}

void AdcsManager::publish(bool sensed, const Os::RawTime& runStart) {
    this->tlmWrite_SatState(this->m_satState);
    this->tlmWrite_Controller(static_cast<project::AdcsController::T>(this->m_controller));
    this->tlmWrite_Mode(toTlm(this->m_mode));
    if (sensed) {
        this->tlmWrite_Gyro(toImuVector(this->m_gyro));
        this->tlmWrite_GyroStatus(toTlm(this->m_gyroStatus));
        this->tlmWrite_Mag(toImuVector(this->m_mag));
        this->tlmWrite_MagStatus(toTlm(this->m_magStatus));
    }
    this->tlmWrite_Dipole(project::AdcsDipole({this->m_dipole.x, this->m_dipole.y, this->m_dipole.z}));
    project::CoilThrottles throttles;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        throttles[coil] = this->m_throttle[coil];
    }
    this->tlmWrite_Throttles(throttles);
    project::CoilAvailability available;
    for (U32 coil = 0; coil < AdcsLogic::COIL_COUNT; coil++) {
        available[coil] = this->m_coilAvailable[coil];
    }
    this->tlmWrite_CoilsAvailable(available);
    this->tlmWrite_CoilsPowered(this->m_coilsPowered);
    this->tlmWrite_CycleTimeUs(elapsedUs(runStart));
    this->publishMemoryStats();
}

void AdcsManager::publishMemoryStats() {
#ifdef __ZEPHYR__
#if defined(CONFIG_SYS_HEAP_RUNTIME_STATS)
    struct sys_memory_stats heap;
    if (malloc_runtime_stats_get(&heap) == 0) {
        this->tlmWrite_HeapAllocatedBytes(static_cast<U32>(heap.allocated_bytes));
        this->tlmWrite_HeapFreeBytes(static_cast<U32>(heap.free_bytes));
        this->tlmWrite_HeapPeakBytes(static_cast<U32>(heap.max_allocated_bytes));
    }
#endif
#if defined(CONFIG_INIT_STACKS) && defined(CONFIG_THREAD_STACK_INFO)
    size_t unused = 0;
    if (k_thread_stack_space_get(k_current_get(), &unused) == 0) {
        this->tlmWrite_AdcsStackUnusedBytes(static_cast<U32>(unused));
    }
#if defined(CONFIG_THREAD_MONITOR)
    size_t minUnused = SIZE_MAX;
    k_thread_foreach_unlocked(minTaskStackCallback, &minUnused);
    if (minUnused != SIZE_MAX) {
        this->tlmWrite_MinTaskStackUnusedBytes(static_cast<U32>(minUnused));
    }
    size_t peakSum = 0;
    k_thread_foreach_unlocked(stackPeakSumCallback, &peakSum);
    this->tlmWrite_AllStacksPeakBytes(static_cast<U32>(peakSum));
#endif
#endif
#endif
}

void AdcsManager::sleepAtLeastUs(U32 microseconds) {
    const U32 milliseconds = (microseconds + 999U) / 1000U;
    (void)Os::Task::delay(Fw::TimeInterval(milliseconds / 1000U, (milliseconds % 1000U) * 1000U));
}

void AdcsManager::sleepUntilUs(const Os::RawTime& start, U32 offsetUs) {
    const U32 elapsed = elapsedUs(start);
    if (elapsed < offsetUs) {
        sleepAtLeastUs(offsetUs - elapsed);
    }
}

U32 AdcsManager::elapsedUs(const Os::RawTime& start) {
    Os::RawTime now;
    (void)now.now();
    U32 elapsed = 0;
    if (now.getDiffUsec(start, elapsed) != Os::RawTime::Status::OP_OK) {
        return std::numeric_limits<U32>::max();
    }
    return elapsed;
}

}  // namespace project
