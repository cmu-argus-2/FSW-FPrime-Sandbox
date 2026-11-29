module project {

    # ----------------------------------------------------------------------
    # Types
    #
    # Values match AdcsLogic.hpp, which uses the same numbering.
    # ----------------------------------------------------------------------

    @ ADCS mode, from the angular rate.
    enum AdcsMode: U8 {
        TUMBLING = 0     @< Spinning faster than the stable bound
        STABLE = 1       @< Within the stable bound, still being detumbled
        SUN_POINTING = 2 @< Reserved for the sun-pointing controller
        ACS_OFF = 3      @< Detumbled; control is off
        VF_TUMBLING = 4  @< Too fast for the coils to help; control is off
    }

    @ Control law. Sun pointing needs the sun vector, which this task does
    @ not compute yet.
    enum AdcsController: U8 {
        BDOT = 0   @< Oppose the rate of change of the magnetic field
        BCROSS = 1 @< u = -k (B x omega)
    }

    @ Satellite operating state, as the state manager will report it.
    enum SatelliteState: U8 {
        STARTUP = 0
        DETUMBLING = 1
        NOMINAL = 2
        LOW_POWER = 3
        EXPERIMENT = 4
    }

    @ Result of a sensor reading's plausibility check.
    enum AdcsSensorStatus: U8 {
        OK = 0
        GYRO_FAIL = 21 @< Read failed, or faster than 2000 deg/s
        MAG_FAIL = 31  @< Read failed, or outside 1 uT..2.5 mT
    }

    @ Dipole command, before allocation to the coils. Each axis in -1..1.
    array AdcsDipole = [3] F32

    @ Normalized throttle per coil: XP, XM, YP, YM, ZP, ZM. Each in -1..1.
    array CoilThrottles = [6] F32

    @ Whether each coil driver is answering, in the same order
    array CoilAvailability = [6] bool

    # ----------------------------------------------------------------------
    # Component
    # ----------------------------------------------------------------------

    @ ADCS task: detumbling with the B-dot or B-cross control law.
    @
    @ Each 1 Hz run reads the magnetometer and the gyroscope, updates the
    @ mode, then runs one blocking control cycle on this thread:
    @
    @ - B-dot: six magnetometer samples exactly 80 ms apart, the coils on
    @   for 500 ms, then off (about 0.9 s).
    @ - B-cross: the gyroscope re-read and the coils updated every 50 ms
    @   until 950 ms after the tick, then off.
    @
    @ Both cycles wait on fixed offsets from the start of the run rather than
    @ for an interval after each step, so the steps keep their spacing and
    @ the run always ends before the next tick.
    @
    @ A coil counts as available once its driver answers. Every 10 runs the
    @ task tries each unavailable coil again with a zero throttle, and a coil
    @ whose command fails is unavailable until it answers again. The
    @ allocator spreads the dipole over the available coils only. A coil
    @ port left unconnected is never available.
    @
    @ The satellite state gates the run: STARTUP does nothing, LOW_POWER
    @ skips sensing and control, and DETUMBLING and NOMINAL set the
    @ gyroscope range to 2000 and 125 deg/s.
    @
    @ The task owns COIL_EN, the supply of all six coil drivers. It zeroes
    @ the coils and switches the supply off in LOW_POWER and while control
    @ is off (ACS_OFF, VF_TUMBLING), and switches it back on before a
    @ control cycle. The drivers are told each time, as they lose their
    @ registers with their supply; once it is back on, every coil is tried
    @ again at once.
    @
    @ Known limitations, until the parts they need exist:
    @ - The satellite state and the controller are set by command rather
    @   than by the state manager and persistent storage.
    @ - The magnetometer is used uncalibrated (zero bias, unit scale).
    active component AdcsManager {

        # ----------------------------------------------------------------------
        # Scheduling
        # ----------------------------------------------------------------------

        @ 1 Hz tick from Base.rateGroup_1Hz. Every run ends within 950 ms of
        @ its tick, so a tick never waits behind the previous run. `drop`
        @ only matters if that fails: ticks then queue, and once the queue is
        @ full the newest is discarded rather than asserting.
        async input port run: Svc.Sched drop

        # ----------------------------------------------------------------------
        # IMU
        # ----------------------------------------------------------------------

        @ Boot the IMU. Retried on every run until it succeeds.
        output port imuBoot: project.ImuBoot

        @ Gyroscope, rad/s
        output port imuReadGyro: project.ImuVectorRead

        @ Magnetometer, uT
        output port imuReadMag: project.ImuVectorRead

        @ Read the gyroscope range back from the part
        output port imuGetGyroRange: project.ImuGyroRangeGet

        @ Change the gyroscope range
        output port imuSetGyroRange: project.ImuGyroRangeSet

        # ----------------------------------------------------------------------
        # Magnetorquers
        # ----------------------------------------------------------------------

        @ One per coil, in CoilThrottles order: XP, XM, YP, YM, ZP, ZM
        output port coilThrottle: [6] project.CoilThrottleSet

        @ COIL_EN, the supply of all six coil drivers
        output port coilPower: Drv.GpioWrite

        @ Tell each coil driver when COIL_EN changes, in the same order
        output port coilPowerState: [6] project.CoilPowerState

        # ----------------------------------------------------------------------
        # Commands
        #
        # Async: each is handled between runs, on this thread, so it can never
        # change the state or the controller partway through a cycle.
        # ----------------------------------------------------------------------

        @ Select the control law. Takes effect on the next run.
        async command SET_CONTROLLER(
            controller: AdcsController @< The control law to use
        ) \
            opcode 0

        @ Set the satellite state, standing in for the state manager.
        @ Takes effect on the next run.
        async command SET_SATELLITE_STATE(
            $state: SatelliteState @< The state to run in
        ) \
            opcode 1

        # ----------------------------------------------------------------------
        # Telemetry
        # ----------------------------------------------------------------------

        @ Satellite state the task is running in
        telemetry SatState: SatelliteState

        @ Control law in use
        telemetry Controller: AdcsController

        @ Mode after this run's update
        telemetry Mode: AdcsMode

        @ Angular rate in rad/s, from the last gyroscope read of the run
        telemetry Gyro: ImuVector

        @ Gyroscope plausibility check result
        telemetry GyroStatus: AdcsSensorStatus

        @ Magnetic field in T, from the last magnetometer read of the run
        telemetry Mag: ImuVector

        @ Magnetometer plausibility check result
        telemetry MagStatus: AdcsSensorStatus

        @ Dipole command of the run's last control step, before allocation
        telemetry Dipole: AdcsDipole

        @ Throttle allocated to each coil by the run's last control step
        telemetry Throttles: CoilThrottles

        @ Coils the run's allocation could use
        telemetry CoilsAvailable: CoilAvailability

        @ Whether COIL_EN is on
        telemetry CoilsPowered: bool

        @ Time the run took, from the tick to the end of the control cycle,
        @ in microseconds
        telemetry CycleTimeUs: U32

        # Memory, for measuring the task. Published every run, but only in a
        # build that turns on Zephyr's heap and stack statistics (AdcsMin);
        # elsewhere these channels never update.

        @ Bench: malloc heap bytes in use
        telemetry HeapAllocatedBytes: U32

        @ Bench: malloc heap bytes still free (remaining RAM headroom)
        telemetry HeapFreeBytes: U32

        @ Bench: most heap bytes ever in use since boot
        telemetry HeapPeakBytes: U32

        @ Bench: ADCS thread stack never touched since boot, bytes
        telemetry AdcsStackUnusedBytes: U32

        @ Bench: smallest never-touched stack among the 8 KiB task threads
        telemetry MinTaskStackUnusedBytes: U32

        @ Bench: deepest stack use since boot, summed over every thread
        @ (F Prime tasks, main, idle and Zephyr's own), bytes. Interrupt
        @ stacks are not threads and are not included.
        telemetry AllStacksPeakBytes: U32

        # ----------------------------------------------------------------------
        # Events
        # ----------------------------------------------------------------------

        @ The mode changed.
        event ModeChanged(
            previous: AdcsMode @< Mode before this run
            current: AdcsMode @< Mode from this run on
        ) \
            severity activity high \
            format "ADCS mode {} -> {}"

        @ COIL_EN was switched.
        event CoilPowerSwitched(
            powered: bool @< Whether the coil supply is now on
        ) \
            severity activity low \
            format "ADCS coil supply on: {}"

        @ COIL_EN could not be switched; the supply stays as it was.
        event CoilPowerFailed(
            powered: bool @< The state that was asked for
            status: Drv.GpioStatus @< What the GPIO driver returned
        ) \
            severity warning high \
            format "ADCS could not switch the coil supply to {}: {}" \
            throttle 5

        @ SET_CONTROLLER was accepted.
        event ControllerSet(
            controller: AdcsController @< The new control law
        ) \
            severity activity high \
            format "ADCS controller set to {}"

        @ SET_SATELLITE_STATE was accepted.
        event SatelliteStateSet(
            $state: SatelliteState @< The new state
        ) \
            severity activity high \
            format "ADCS satellite state set to {}"

        # ----------------------------------------------------------------------
        # Standard AC ports
        # ----------------------------------------------------------------------

        @ Port for requesting the current time, used to timestamp events and
        @ telemetry.
        time get port timeCaller

        @ Enables command handling
        import Fw.Command

        @ Enables event handling
        import Fw.Event

        @ Enables telemetry channel handling
        import Fw.Channel
    }
}
