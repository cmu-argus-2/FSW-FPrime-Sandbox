#####
# 'EpsAdcsMinTuned' Deployment:
#
# EpsAdcsMin with F Prime and Zephyr cut to the least they need: smaller
# queues, buffers and stacks, and no object names, text logging or debug
# features. The tuned row next to EpsAdcsMin's defaults. Selected with
# -DARGUS_DEPLOYMENT=EpsAdcsMinTuned; see project/CMakeLists.txt. Its build settings
# (thread pool, telemetry packetizer limits) are in deployment.cmake.
#
#####

add_fprime_subdirectory("${CMAKE_CURRENT_LIST_DIR}/Top/")

register_fprime_zephyr_deployment(
    SOURCES
        "${CMAKE_CURRENT_LIST_DIR}/Main.cpp"
    DEPENDS
        ${FPRIME_CURRENT_MODULE}_Top
)
