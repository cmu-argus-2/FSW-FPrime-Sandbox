# A deployment can replace BaseSizes.fpp (queue depths, stack size, comms
# buffers) with its own by setting ARGUS_BASE_SIZES_FPP in its
# deployment.cmake (see the root CMakeLists.txt).
if (NOT DEFINED ARGUS_BASE_SIZES_FPP)
    set(ARGUS_BASE_SIZES_FPP "${CMAKE_CURRENT_LIST_DIR}/BaseSizes.fpp")
endif()

register_fprime_module(
    EXCLUDE_FROM_ALL
    AUTOCODER_INPUTS
        "${CMAKE_CURRENT_LIST_DIR}/Base.fpp"
        "${ARGUS_BASE_SIZES_FPP}"
    HEADERS
        "${CMAKE_CURRENT_LIST_DIR}/SubtopologyTopologyDefs.hpp"
    INTERFACE
)
