// ======================================================================
// \title  AdcsManager.hpp
// \brief  ADCS task: detumbling with the B-dot or B-cross control law.
//
// The decisions (sensor checks, control laws, coil allocation, mode rules)
// are the pure functions in AdcsLogic.hpp. This class owns the timing, the
// IMU and the telemetry.
// ======================================================================

#ifndef project_AdcsManager_HPP
#define project_AdcsManager_HPP

#include "Os/RawTime.hpp"
#include "project/Tasks/AdcsManager/AdcsLogic.hpp"
#include "project/Tasks/AdcsManager/AdcsManagerComponentAc.hpp"

namespace project {

class AdcsManager final : public AdcsManagerComponentBase {
  public:
    // ----------------------------------------------------------------------
    // Control cycle timing, in microseconds
    // ----------------------------------------------------------------------

    //! Every run ends within this time of its tick, leaving the rest of the
    //! 1 s period for tick jitter and the next run's start. A run that
    //! finished late would delay the next one, and the delays would add up.
    static constexpr U32 RUN_BUDGET_US = 950000;

    //! B-dot: spacing of the six magnetometer samples, which the derivative
    //! assumes exactly. The IMU refreshes its magnetometer data every 80 ms
    //! (12.5 Hz), so each sample is new.
    static constexpr U32 MAG_SAMPLE_INTERVAL_US = 80000;

    //! B-dot: how long the coils stay on after the samples, cut short if
    //! the run would otherwise overrun RUN_BUDGET_US.
    static constexpr U32 BDOT_COILS_ON_US = 500000;

    //! B-cross: gyroscope and coil update period. Steps run on a fixed grid
    //! until the next one would end past RUN_BUDGET_US.
    static constexpr U32 BCROSS_STEP_US = 50000;

    //! Coils that are not answering are tried again on every this many runs,
    //! as a bus with no chip on it can take hundreds of ms to time out.
    static constexpr U32 COIL_PROBE_INTERVAL_RUNS = 10;

    //! Wait between switching COIL_EN on and the first access to the coil
    //! drivers, for their supply and logic to come up. A conservative
    //! margin, short against the run budget.
    static constexpr U32 COIL_POWER_UP_US = 10000;

    explicit AdcsManager(const char* const compName);
    ~AdcsManager() override;

  private:
    // ----------------------------------------------------------------------
    // Handlers
    // ----------------------------------------------------------------------

    //! One run: sense, update the mode, then one blocking control cycle.
    void run_handler(FwIndexType portNum, U32 context) override;

    void SET_CONTROLLER_cmdHandler(FwOpcodeType opCode, U32 cmdSeq, const project::AdcsController& controller) override;
    void SET_SATELLITE_STATE_cmdHandler(FwOpcodeType opCode, U32 cmdSeq, const project::SatelliteState& state) override;

    // ----------------------------------------------------------------------
    // Steps of a run
    // ----------------------------------------------------------------------

    //! Read and check the magnetometer, in T. A failed read is MAG_FAIL.
    AdcsLogic::Status readMag(AdcsLogic::Vec3& field);

    //! Read and check the gyroscope, in rad/s. A failed read is GYRO_FAIL.
    AdcsLogic::Status readGyro(AdcsLogic::Vec3& rate);

    //! Set the gyroscope range the satellite state calls for: 2000 deg/s
    //! while detumbling, 125 deg/s in nominal (finest resolution). The range
    //! is read first and written only if it differs.
    void applyGyroRangeForState();

    //! Advance the mode, reporting a change.
    void updateMode();

    //! Six magnetometer samples MAG_SAMPLE_INTERVAL_US apart, the B-dot
    //! command for the coils, then the coils on for BDOT_COILS_ON_US and off.
    void bdotCycle(const Os::RawTime& runStart);

    //! The gyroscope re-read and the B-cross command updated every
    //! BCROSS_STEP_US until the run budget is used, then the coils off.
    void bcrossCycle(const Os::RawTime& runStart);

    //! Allocate m_dipole to the coils and command them.
    void allocateAndCommand();

    //! Zero the dipole and the coils.
    void stopControl();

    //! Every COIL_PROBE_INTERVAL_RUNS runs, starting with the first: try
    //! every unavailable, connected coil with a zero throttle, and mark the
    //! ones that answer available.
    void probeCoils();

    //! Send each available coil its throttle, and a zero to any coil that
    //! may still be driving. A coil whose command fails becomes unavailable;
    //! one that answers becomes available.
    void commandCoils(const F32 throttle[AdcsLogic::COIL_COUNT]);

    //! Switch COIL_EN, if it is connected and not already in that state.
    //! Off: the drivers are told first, then the supply is cut, and every
    //! coil becomes unavailable. On: the supply is switched on, the drivers
    //! are told once it has had COIL_POWER_UP_US to come up, and every coil
    //! is tried on the next probe, which is made due at once. The caller
    //! zeroes the coils before switching them off.
    void setCoilPower(bool powered);

    //! Tell every connected coil driver whether COIL_EN is on.
    void reportCoilPower(bool powered);

    //! Publish this run's telemetry. `sensed` is false when the run skipped
    //! the sensors (LOW_POWER), so their channels are left unchanged.
    void publish(bool sensed, const Os::RawTime& runStart);

    //! Publish heap and stack use. Does nothing unless the build turns on
    //! Zephyr's heap runtime statistics and stack initialization.
    void publishMemoryStats();

    //! Sleep for at least `microseconds`. The Zephyr task delay sleeps whole
    //! milliseconds and truncates, so this rounds up.
    static void sleepAtLeastUs(U32 microseconds);

    //! Sleep until at least `offsetUs` after `start`; return at once if that
    //! time has passed. Waiting on fixed offsets keeps a sequence of waits
    //! from accumulating each one's rounding.
    static void sleepUntilUs(const Os::RawTime& start, U32 offsetUs);

    //! Microseconds since `start`. A clock failure reads as the largest
    //! value, so a wait that depends on it ends instead of running forever.
    static U32 elapsedUs(const Os::RawTime& start);

    // ----------------------------------------------------------------------
    // State
    // ----------------------------------------------------------------------

    project::SatelliteState m_satState;
    AdcsLogic::Controller m_controller;
    AdcsLogic::Mode m_mode;

    //! Set once the IMU has booted; until then each run retries the boot.
    bool m_imuBooted;

    AdcsLogic::Vec3 m_gyro;
    AdcsLogic::Status m_gyroStatus;
    AdcsLogic::Vec3 m_mag;
    AdcsLogic::Status m_magStatus;

    AdcsLogic::Vec3 m_dipole;
    F32 m_throttle[AdcsLogic::COIL_COUNT];

    //! Which coils answered their last command
    bool m_coilAvailable[AdcsLogic::COIL_COUNT];

    //! Which coils may still be driving: sent a non-zero throttle, and no
    //! zero has got through since. Such a coil is sent zeros even while
    //! unavailable.
    bool m_coilMaybeOn[AdcsLogic::COIL_COUNT];

    //! Runs left before unavailable coils are tried again
    U32 m_runsUntilProbe;

    //! Whether COIL_EN is on. The subtopology drives it high at boot.
    bool m_coilsPowered;
};

}  // namespace project

#endif
