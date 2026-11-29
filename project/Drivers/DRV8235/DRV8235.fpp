module project {

    @ One bench sample from a DRV8235. Published as a single channel so six
    @ coils take six of the telemetry packetizer's channel slots, not thirty.
    struct DRV8235Reading {
        voltageCode: U8 @< VMTR register
        currentCode: U8 @< IMTR register
        voltageMv: I32 @< Coil voltage in mV, negative in reverse
        currentMa: I32 @< Coil current in mA, negative in reverse
        faultStatus: U8 @< FAULT_STATUS register
    }

    @ Drive one magnetorquer coil. Throttle runs from -1 (full reverse) to 1
    @ (full forward) and is clamped to that range; 0 brakes the bridge.
    port CoilThrottleSet(value: F32) -> Drv.I2cStatus

    @ Tell a coil driver whether its supply (COIL_EN) is on
    port CoilPowerState(powered: bool)

    @ DRV8235 H-bridge driver for one magnetorquer coil.
    @
    @ The chip is unpowered until COIL_EN is high, so configure() only stores
    @ the address. The register setup runs on the first access, and runs again
    @ after any bus failure, so a coil rail that is switched off and back on
    @ is set up again once it answers.
    @
    @ Whoever switches COIL_EN reports it through powerState. While the
    @ supply is off, every entry point returns I2C_OPEN_ERR without touching
    @ the bus or logging, as an unpowered chip cannot answer; once it is back
    @ on, the next access sets the chip up again, since it lost its registers.
    passive component DRV8235 {

        @ EPS task entry point: coil voltage and current. Both are negative
        @ while the bridge drives in reverse. Publishes no telemetry; the
        @ caller owns reporting.
        guarded input port read: project.PowerRead

        @ Rate group entry point for bench bring-up: sample, read the fault
        @ register, and publish telemetry. Not connected in flight.
        guarded input port poll: Svc.Sched

        @ ADCS task entry point: set the coil's target voltage and direction
        guarded input port setThrottle: project.CoilThrottleSet

        @ COIL_EN switched off or on. The supply is assumed on until told
        @ otherwise, as the subtopology drives COIL_EN high at boot.
        guarded input port powerState: project.CoilPowerState

        @ Bench bring-up: drive the coil from the ground, as setThrottle does.
        @ The coil keeps this throttle until the next command or setThrottle
        @ call. Full throttle is the coil's 6.0 V rating, WSET_VSET code 35.
        guarded command SET_THROTTLE(
            value: F32 @< Throttle, -1 (full reverse) to 1 (full forward); 0 brakes
        ) opcode 0

        @ The throttle last written to the chip, after clamping
        telemetry Throttle: F32

        @ A SET_THROTTLE command reached the chip
        event ThrottleCommanded(value: F32, vset: U8, bridge: U8) \
            severity activity high \
            format "DRV8235 throttle {.3f}: WSET_VSET={}, bridge={} (1 reverse, 2 forward, 3 brake)"

        @ Register read: write the register index, read one byte back
        output port busWriteRead: Drv.I2cWriteRead

        @ Register write: [register index, value]
        output port busWrite: Drv.I2c

        time get port timeCaller

        @ Bench poll only: raw registers, decoded values and fault flags
        telemetry Reading: DRV8235Reading update always

        event ConfigurationError(address: U32) \
            severity warning high format "Invalid DRV8235 config: addr={}"

        @ Throttled because both entry points run every cycle: a dead bus would
        @ otherwise emit one event per read. A successful read re-arms it.
        event I2cError(regAddr: U8, status: Drv.I2cStatus) \
            severity warning high format "DRV8235 I2C access to register {} failed: {}" \
            throttle 10

        @ The chip reported a fault. Stall, overcurrent and overtemperature
        @ disable the outputs until the flags are cleared. This driver does
        @ not clear them on its own; clearing is a deliberate action for
        @ whoever owns the coils.
        event DeviceFault(faultStatus: U8) \
            severity warning high format "DRV8235 fault, FAULT_STATUS=0x{x}" \
            throttle 5

        @ Register setup finished; the outputs are enabled and coasting at 0 V
        event Initialized(address: U32) \
            severity activity low format "DRV8235 at addr {} initialized"

        import Fw.Channel
        import Fw.Command
        import Fw.Event
    }
}
