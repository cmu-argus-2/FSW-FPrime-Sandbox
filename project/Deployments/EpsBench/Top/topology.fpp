module EpsBench {

  @ The EPS subsystem with only the plumbing it needs: no other subsystem
  @ is present, so it can be flashed to the flatsat to bring up an EPS
  @ driver, and its timing and memory use measured without ADCS or
  @ payload work in the way.
  deployment topology EpsBench {

  # ----------------------------------------------------------------------
  # Subtopology imports
  # ----------------------------------------------------------------------
    import Base.Subtopology
    import Ground.Subtopology
    import Board.Subtopology
    import Eps.Subtopology
    # Magnetorquer bench test only: the IMU's magnetometer shows each coil's
    # field, and the 0.5 Hz rate group polls the coil drivers.
    import Base.SlowRateGroup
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

    include "EpsBenchPackets.fppi"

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

    connections CoilBenchTest {
      # Magnetorquer bench test only. Drive a coil with its SET_THROTTLE
      # command and watch Adcs.imu.Mag change.
      #
      # IMU on i2c0, read every second (the first tick boots it).
      Adcs.imu.busWriteRead -> Board.i2c0.writeRead
      Adcs.imu.busWrite -> Board.i2c0.write
      Base.rateGroup_1Hz.RateGroupMemberOut[7] -> Adcs.imu.run

      # Coil voltage, current and fault flags every 2 s, in the CoilsBench
      # packet (group 2: send Base.tlmSend.SET_LEVEL 2 to see it).
      Base.rateGroup_0_5Hz.RateGroupMemberOut[0] -> Eps.coilXp.poll
      Base.rateGroup_0_5Hz.RateGroupMemberOut[1] -> Eps.coilXm.poll
      Base.rateGroup_0_5Hz.RateGroupMemberOut[2] -> Eps.coilYp.poll
      Base.rateGroup_0_5Hz.RateGroupMemberOut[3] -> Eps.coilYm.poll
      Base.rateGroup_0_5Hz.RateGroupMemberOut[4] -> Eps.coilZp.poll
      Base.rateGroup_0_5Hz.RateGroupMemberOut[5] -> Eps.coilZm.poll
    }

  }

}