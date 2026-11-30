# Telemetry packets for EpsAdcsMinTuned, laid out for the least packetizer RAM
# rather than reusing the subtopologies' packet files. Each packet reserves a
# full 512-byte com buffer in the packetizer, so the channels are packed into
# one packet per update rate instead of one per component.
#
# Channels added to Base, Eps, the ADCS task or the IMU must be added here
# too (the build fails until they are), and config/TlmPacketizerCfg.hpp
# updated to match.

telemetry packets EpsAdcsMinTunedPackets {

  @ Updated every run of either task (1 Hz)
  packet EveryRun id 1 group 1 {
    Eps.epsManager.RunCount
    Eps.epsManager.Alerts
    Eps.batteryHeaters.Heater0Enabled
    Eps.batteryHeaters.Heater1Enabled

    Adcs.adcsManager.SatState
    Adcs.adcsManager.Controller
    Adcs.adcsManager.Mode
    Adcs.adcsManager.Gyro
    Adcs.adcsManager.GyroStatus
    Adcs.adcsManager.Mag
    Adcs.adcsManager.MagStatus
    Adcs.adcsManager.Dipole
    Adcs.adcsManager.Throttles
    Adcs.adcsManager.CoilsAvailable
    Adcs.adcsManager.CoilsPowered
    Adcs.adcsManager.CycleTimeUs

    Adcs.adcsManager.HeapAllocatedBytes
    Adcs.adcsManager.HeapFreeBytes
    Adcs.adcsManager.HeapPeakBytes
    Adcs.adcsManager.AdcsStackUnusedBytes
    Adcs.adcsManager.MinTaskStackUnusedBytes
    Adcs.adcsManager.AllStacksPeakBytes

    Base.rateGroup_1Hz.RgMaxTime
    Base.rateGroup_1Hz.RgCycleSlips
    Base.events.EventsDropped
    Base.comQueue.comQueueDepth
    Base.comQueue.buffQueueDepth
    Base.commsBufferManager.TotalBuffs
    Base.commsBufferManager.CurrBuffs
    Base.commsBufferManager.HiBuffs
    Base.commsBufferManager.NoBuffs
    Base.commsBufferManager.EmptyBuffs
  }

  @ Updated every fuel gauge cycle (every 5th EPS run)
  packet FuelGaugeCycle id 2 group 1 {
    Eps.epsManager.Data

    Eps.fuelGauge.Status
    Eps.fuelGauge.Voltage
    Eps.fuelGauge.Current
    Eps.fuelGauge.MidVoltage
    Eps.fuelGauge.StateOfCharge
    Eps.fuelGauge.RemainingCapacity
    Eps.fuelGauge.FullCapacity
    Eps.fuelGauge.Cycles
    Eps.fuelGauge.TimeToEmpty
    Eps.fuelGauge.TimeSincePowerUp
    Eps.fuelGauge.TimeToFull
    Eps.fuelGauge.Temperature
    Eps.fuelGauge.TemperatureAin1
    Eps.fuelGauge.TemperatureAin2
    Eps.fuelGauge.TemperatureDie
  }

} omit {
  # The packetizer's readback of its own group settings: only useful when
  # changing them, which needs commands this image cannot receive.
  Base.tlmSend.GroupConfigs
  Base.tlmSend.SectionEnabled

  # Written only by the drivers' bench entry points (IMU run, power monitor
  # and coil poll), which this image does not connect, or repeating what a
  # task already publishes: EPS reports the power monitors and coils in
  # Data, and ADCS the coil throttles in Throttles.
  Adcs.imu.Gyro
  Adcs.imu.Accel
  Adcs.imu.Mag
  Adcs.imu.PmuStatus
  Eps.pmMainboard.VoltageCode
  Eps.pmMainboard.CurrentCode
  Eps.pmMainboard.VoltageMv
  Eps.pmMainboard.CurrentMa
  Eps.pmGps.VoltageCode
  Eps.pmGps.CurrentCode
  Eps.pmGps.VoltageMv
  Eps.pmGps.CurrentMa
  Eps.pmRadio.VoltageCode
  Eps.pmRadio.CurrentCode
  Eps.pmRadio.VoltageMv
  Eps.pmRadio.CurrentMa
  Eps.pmJetson.VoltageCode
  Eps.pmJetson.CurrentCode
  Eps.pmJetson.VoltageMv
  Eps.pmJetson.CurrentMa
  Eps.coilXp.Reading
  Eps.coilXm.Reading
  Eps.coilYp.Reading
  Eps.coilYm.Reading
  Eps.coilZp.Reading
  Eps.coilZm.Reading
  Eps.coilXp.Throttle
  Eps.coilXm.Throttle
  Eps.coilYp.Throttle
  Eps.coilYm.Throttle
  Eps.coilZp.Throttle
  Eps.coilZm.Throttle
}
