module EpsAdcsMinTuned {

  @ The EPS and ADCS tasks running together, with their drivers and the
  @ least F Prime needed to run them and see their output: Base (one 1 Hz
  @ rate group, time, and a one-way downlink of events and telemetry) and
  @ nothing else. There is no uplink, so it cannot be commanded: ADCS runs
  @ as it starts up, DETUMBLING with B-dot. Use Argus to command it.
  @
  @ The same topology as EpsAdcsMin, built with F Prime and Zephyr cut to
  @ the least they need (deployment.cmake, deployment.conf and
  @ config/BaseSizes.fpp): the tuned row for comparing EPS and ADCS together
  @ with the other ports, next to EpsAdcsMin's defaults. The wiring is Argus's,
  @ without Ground and the light sensors, which the ADCS task does not use.
  @ Its telemetry packetizer is sized to exactly this packet set
  @ (config/TlmPacketizerCfg.hpp, applied by deployment.cmake).
  deployment topology EpsAdcsMinTuned {

  # ----------------------------------------------------------------------
  # Instances
  # ----------------------------------------------------------------------
    import Base.Subtopology

    # All of Eps: the EPS task, its power monitors, fuel gauge and heaters,
    # and the coil drivers and COIL_EN, which ADCS drives and EPS reads
    import Eps.Subtopology

    # Only the parts of Adcs the task uses: the light sensors are left out
    instance Adcs.adcsManager
    instance Adcs.imu

    # Both buses: the IMU and the minus faces on i2c0; the plus faces and
    # every EPS part on i2c1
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

    include "EpsAdcsMinTunedPackets.fppi"

  # ----------------------------------------------------------------------
  # Direct graph specifiers. The same wiring as Argus.
  # ----------------------------------------------------------------------

    connections EpsWiring {
      # EPS task on the 1 Hz rate group (Base uses members 0-3), at the
      # same member as in Argus
      Base.rateGroup_1Hz.RateGroupMemberOut[6] -> Eps.epsManager.run

      # Power monitors on I2C1
      Eps.pmMainboard.i2cWrite -> Board.i2c1.write
      Eps.pmMainboard.i2cRead  -> Board.i2c1.read
      Eps.pmGps.i2cWrite       -> Board.i2c1.write
      Eps.pmGps.i2cRead        -> Board.i2c1.read
      Eps.pmRadio.i2cWrite     -> Board.i2c1.write
      Eps.pmRadio.i2cRead      -> Board.i2c1.read
      Eps.pmJetson.i2cWrite    -> Board.i2c1.write
      Eps.pmJetson.i2cRead     -> Board.i2c1.read

      # Fuel gauge on I2C1
      Eps.fuelGauge.busWriteRead -> Board.i2c1.writeRead
      Eps.fuelGauge.busWrite     -> Board.i2c1.write

      # Torque coil drivers: plus faces on I2C1, minus faces on I2C0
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

    connections AdcsWiring {
      # ADCS task on the 1 Hz rate group, after the EPS task, as in Argus
      Base.rateGroup_1Hz.RateGroupMemberOut[7] -> Adcs.adcsManager.run

      # IMU, on I2C0
      Adcs.adcsManager.imuBoot -> Adcs.imu.boot
      Adcs.adcsManager.imuReadGyro -> Adcs.imu.readGyro
      Adcs.adcsManager.imuReadMag -> Adcs.imu.readMag
      Adcs.adcsManager.imuGetGyroRange -> Adcs.imu.getGyroRange
      Adcs.adcsManager.imuSetGyroRange -> Adcs.imu.setGyroRange
      Adcs.imu.busWriteRead -> Board.i2c0.writeRead
      Adcs.imu.busWrite     -> Board.i2c0.write

      # The ADCS task drives the torque coils and switches COIL_EN; EPS reads
      # the same drivers. Ports in CoilThrottles order.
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
    }

  }

}
