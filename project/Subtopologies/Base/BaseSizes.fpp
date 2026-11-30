# Sizes for the Base subtopology: queue depths, the thread stack size and the
# comms buffers. This is the default, used by every deployment that does not
# name its own in ARGUS_BASE_SIZES_FPP (see CMakeLists.txt); a measurement
# image can shrink them without changing Base itself.

module Base {

  module Default {
    @ Message queue depth of every active component that does not set its own
    constant QUEUE_SIZE = 10
    @ Must match CONFIG_DYNAMIC_THREAD_STACK_SIZE in prj.conf.
    constant STACK_SIZE = 8192
  }

  module ComQueueDepths {
    @ comQueue's own message queue, which takes every event and telemetry
    @ packet before it is sorted into the queues below
    constant messages = 50
    constant events = 20
    constant tlm = 30
    @ Nothing is queued here (there is no file downlink), but ComQueue
    @ asserts that every configured entry has a depth greater than zero.
    constant file = 1
  }

  module BuffMgr {
    @ Big enough for one F Prime frame (a 512-byte com buffer plus header
    @ and CRC) and for one uplink read from the UART driver.
    constant commsBuffSize = 2048
    constant commsBuffCount = 5
  }

}
