# Build settings for EpsAdcsMinTuned, included by the root CMakeLists.txt
# before Zephyr is set up.

# Kconfig on top of prj.conf: thread pool and stacks sized to this
# deployment, Zephyr debug features off, and the heap and stack statistics
list(APPEND EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/deployment.conf")

# Telemetry packetizer sized to this deployment's packet set
set(ARGUS_TLM_PACKETIZER_CFG "${CMAKE_CURRENT_LIST_DIR}/config/TlmPacketizerCfg.hpp")

# Base's queue depths, stack size and comms buffers, cut down
set(ARGUS_BASE_SIZES_FPP "${CMAKE_CURRENT_LIST_DIR}/config/BaseSizes.fpp")

# F Prime features this image does not need (lib/fprime/default/config/FpConfig.h
# guards each with #ifndef):
#   object names: an 80-byte name in every component and port
#   text logging: a formatted string for every event; the GDS decodes events
#     from the dictionary instead
#   toString(): on every struct, enum and array, used only by text logging
#   port tracing, object and queue registration: debugging aids
#   file-ID asserts: a 32-bit file ID instead of every file name as a string
add_compile_definitions(
    FW_OBJECT_NAMES=0
    FW_ENABLE_TEXT_LOGGING=0
    FW_SERIALIZABLE_TO_STRING=0
    FW_PORT_TRACING=0
    FW_OBJECT_REGISTRATION=0
    FW_QUEUE_REGISTRATION=0
    FW_ASSERT_LEVEL=FW_FILEID_ASSERT
)
