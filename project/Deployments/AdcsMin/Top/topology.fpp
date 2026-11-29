module AdcsMin {

  @ The ADCS task and the drivers it uses, with the least F Prime needed to
  @ run them and see their output: Base (one 1 Hz rate group, time, and a
  @ one-way downlink of events and telemetry) and nothing else. There is no
  @ uplink, so it cannot be commanded: the task runs as it starts up,
  @ DETUMBLING with B-dot. Use Argus to command it.
  @
  @ This is the F Prime image for comparing ADCS RAM and flash with the
  @ other ports. Its telemetry packetizer is sized to exactly this packet
  @ set (config/TlmPacketizerCfg.hpp, applied by deployment.cmake).
  deployment topology AdcsMin {

  # ----------------------------------------------------------------------
  # Instances
  # ----------------------------------------------------------------------
    import Base.Subtopology

    # Only the parts of Adcs the task uses: the light sensors are left out.
    instance Adcs.adcsManager
    instance Adcs.imu

    # The coil drivers and COIL_EN live in Eps, which also reads them; the
    # EPS task and the rest of Eps are left out.
    instance Eps.coilEnGpio
    instance Eps.coilXp
    instance Eps.coilXm
    instance Eps.coilYp
    instance Eps.coilYm
    instance Eps.coilZp
    instance Eps.coilZm

    # Both buses: the IMU and the minus faces on i2c0, the plus faces on i2c1
    instance Board.i2c0
    instance Board.i2c1

  # ----------------------------------------------------------------------
  # Pattern graph specifiers. No command, parameter, health or text event
  # connections: those ports stay unconnected, and generated code skips an
  # unconnected event or telemetry port.
  # ----------------------------------------------------------------------

    event connections instance Base.events
    telemetry connections instance Base.tlmSend
    time connections instance Base.chronoTime

  # ----------------------------------------------------------------------
  # Telemetry packets for Base.tlmSend
  # ----------------------------------------------------------------------

    include "AdcsMinPackets.fppi"

  # ----------------------------------------------------------------------
  # Direct graph specifiers. The same wiring as Argus.
  # ----------------------------------------------------------------------

    connections AdcsWiring {
      # ADCS task on the 1 Hz rate group (Base uses members 0-3), at the
      # same member as in Argus
      Base.rateGroup_1Hz.RateGroupMemberOut[7] -> Adcs.adcsManager.run

      # IMU, on i2c0
      Adcs.adcsManager.imuBoot -> Adcs.imu.boot
      Adcs.adcsManager.imuReadGyro -> Adcs.imu.readGyro
      Adcs.adcsManager.imuReadMag -> Adcs.imu.readMag
      Adcs.adcsManager.imuGetGyroRange -> Adcs.imu.getGyroRange
      Adcs.adcsManager.imuSetGyroRange -> Adcs.imu.setGyroRange
      Adcs.imu.busWriteRead -> Board.i2c0.writeRead
      Adcs.imu.busWrite     -> Board.i2c0.write

      # Coils, in CoilThrottles order, and COIL_EN
      Adcs.adcsManager.coilThrottle[0] -> Eps.coilXp.setThrottle
      Adcs.adcsManager.coilThrottle[1] -> Eps.coilXm.setThrottle
      Adcs.adcsManager.coilThrottle[2] -> Eps.coilYp.setThrottle
      Adcs.adcsManager.coilThrottle[3] -> Eps.coilYm.setThrottle
      Adcs.adcsManager.coilThrottle[4] -> Eps.coilZp.setThrottle
      Adcs.adcsManager.coilThrottle[5] -> Eps.coilZm.setThrottle
      Adcs.adcsManager.coilPower -> Eps.coilEnGpio.gpioWrite
      Adcs.adcsManager.coilPowerState[0] -> Eps.coilXp.powerState
      Adcs.adcsManager.coilPowerState[1] -> Eps.coilXm.powerState
      Adcs.adcsManager.coilPowerState[2] -> Eps.coilYp.powerState
      Adcs.adcsManager.coilPowerState[3] -> Eps.coilYm.powerState
      Adcs.adcsManager.coilPowerState[4] -> Eps.coilZp.powerState
      Adcs.adcsManager.coilPowerState[5] -> Eps.coilZm.powerState

      # Coil drivers: plus faces on i2c1, minus faces on i2c0
      Eps.coilXp.busWriteRead -> Board.i2c1.writeRead
      Eps.coilXp.busWrite     -> Board.i2c1.write
      Eps.coilYp.busWriteRead -> Board.i2c1.writeRead
      Eps.coilYp.busWrite     -> Board.i2c1.write
      Eps.coilZp.busWriteRead -> Board.i2c1.writeRead
      Eps.coilZp.busWrite     -> Board.i2c1.write
      Eps.coilXm.busWriteRead -> Board.i2c0.writeRead
      Eps.coilXm.busWrite     -> Board.i2c0.write
      Eps.coilYm.busWriteRead -> Board.i2c0.writeRead
      Eps.coilYm.busWrite     -> Board.i2c0.write
      Eps.coilZm.busWriteRead -> Board.i2c0.writeRead
      Eps.coilZm.busWrite     -> Board.i2c0.write
    }

  }

}
