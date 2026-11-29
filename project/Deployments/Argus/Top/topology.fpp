module Argus {

  @ The flight image: every subsystem, as it will fly. Only task PRs change
  @ this file; drivers are brought up on a subsystem bench first.
  deployment topology Argus {

  # ----------------------------------------------------------------------
  # Subtopology imports
  # ----------------------------------------------------------------------
    import Base.Subtopology
    import Ground.Subtopology
    import Board.Subtopology
    import Eps.Subtopology
    import Adcs.Subtopology

  # ----------------------------------------------------------------------
  # Pattern graph specifiers
  # ----------------------------------------------------------------------

    command connections instance Ground.cmdDisp
    event connections instance Base.events
    telemetry connections instance Base.tlmSend
    time connections instance Base.chronoTime

  # ----------------------------------------------------------------------
  # Telemetry packets for Base.tlmSend, a TlmPacketizer
  # ----------------------------------------------------------------------

    include "ArgusPackets.fppi"

  # ----------------------------------------------------------------------
  # Direct graph specifiers
  # ----------------------------------------------------------------------

    connections EpsWiring {
      # EPS task on the 1 Hz rate group (Base and Ground use members 0-5)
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
      # ADCS task on the 1 Hz rate group, after the EPS task
      Base.rateGroup_1Hz.RateGroupMemberOut[7] -> Adcs.adcsManager.run

      # IMU on I2C0
      Adcs.imu.busWriteRead -> Board.i2c0.writeRead
      Adcs.imu.busWrite     -> Board.i2c0.write

      # The ADCS task drives the torque coils; EPS reads the same drivers
      # for their voltage and current. Ports in CoilThrottles order.
      Adcs.adcsManager.coilThrottle[0] -> Eps.coilXp.setThrottle
      Adcs.adcsManager.coilThrottle[1] -> Eps.coilXm.setThrottle
      Adcs.adcsManager.coilThrottle[2] -> Eps.coilYp.setThrottle
      Adcs.adcsManager.coilThrottle[3] -> Eps.coilYm.setThrottle
      Adcs.adcsManager.coilThrottle[4] -> Eps.coilZp.setThrottle
      Adcs.adcsManager.coilThrottle[5] -> Eps.coilZm.setThrottle

      # The ADCS task switches COIL_EN and tells each driver when it does
      Adcs.adcsManager.coilPower -> Eps.coilEnGpio.gpioWrite
      Adcs.adcsManager.coilPowerState[0] -> Eps.coilXp.powerState
      Adcs.adcsManager.coilPowerState[1] -> Eps.coilXm.powerState
      Adcs.adcsManager.coilPowerState[2] -> Eps.coilYp.powerState
      Adcs.adcsManager.coilPowerState[3] -> Eps.coilYm.powerState
      Adcs.adcsManager.coilPowerState[4] -> Eps.coilZp.powerState
      Adcs.adcsManager.coilPowerState[5] -> Eps.coilZm.powerState

      # The light sensors are not wired: the ADCS task does not use them yet.
    }

  }

}