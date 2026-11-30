# Telemetry packets for AdcsMin, laid out for the least packetizer RAM rather
# than reusing the subtopologies' packet files. Each packet reserves a full
# 512-byte com buffer in the packetizer, and everything that updates here
# updates once per ADCS run, so there is one packet.
#
# Channels added to Base, the ADCS task or the instances above must be added
# here too (the build fails until they are), and config/TlmPacketizerCfg.hpp
# updated to match.

telemetry packets AdcsMinPackets {

  @ Updated every ADCS run (1 Hz)
  packet EveryRun id 1 group 1 {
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

} omit {
  # The packetizer's readback of its own group settings: only useful when
  # changing them, which needs commands this image cannot receive.
  Base.tlmSend.GroupConfigs
  Base.tlmSend.SectionEnabled

  # Written only by the drivers' bench entry points (IMU run, coil poll),
  # which AdcsMin does not connect, or repeating what the ADCS task already
  # publishes (each coil's Throttle is in Throttles).
  Adcs.imu.Gyro
  Adcs.imu.Accel
  Adcs.imu.Mag
  Adcs.imu.PmuStatus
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
