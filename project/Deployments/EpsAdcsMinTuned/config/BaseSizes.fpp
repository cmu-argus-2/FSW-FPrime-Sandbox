# Base sizes for EpsAdcsMinTuned, replacing project/Subtopologies/Base/BaseSizes.fpp
# (see ../deployment.cmake). Each is cut to what a 1 Hz image with two
# packets and no uplink needs. The queues that take events and telemetry drop
# rather than assert when full, so a burst (the events at boot) can lose
# messages but cannot stop the image.

module Base {

  module Default {
    @ Each active component gets at most one tick or message a second
    constant QUEUE_SIZE = 3
    @ The deepest F Prime thread used 3.3 KB of 8 KiB at the defaults.
    @ Must match CONFIG_DYNAMIC_THREAD_STACK_SIZE in deployment.conf.
    constant STACK_SIZE = 4096
  }

  module ComQueueDepths {
    @ Each entry holds a full 512-byte com buffer
    constant messages = 6
    constant events = 4
    constant tlm = 2
    constant file = 1
  }

  module BuffMgr {
    @ One F Prime frame each: a 512-byte com buffer plus header and CRC.
    @ No uplink, so the UART driver takes none.
    constant commsBuffSize = 600
    constant commsBuffCount = 2
  }

}
