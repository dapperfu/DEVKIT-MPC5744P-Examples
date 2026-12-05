########################################################################
# DEVKIT-MPC5744P-Examples CMake directory rules
#
# Included by the CMakeLists.txt of every directory that holds other
# directories (the repository root, examples/ and each category in
# examples/), AFTER project(). The CMake counterpart of make/subdirs.mk: it
# adds every subdirectory that has a CMakeLists.txt, so a build configured
# in any directory builds every project below it.
#
# Optional Variables (set before inclusion):
#   DEVKIT_SUBDIRS - Subdirectories to add (default: every subdirectory with
#                    a CMakeLists.txt, in alphabetical order)
########################################################################

if(NOT DEFINED DEVKIT_SUBDIRS)
    file(GLOB DEVKIT_SUBDIR_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/*/CMakeLists.txt")
    set(DEVKIT_SUBDIRS "")
    foreach(DEVKIT_SUBDIR_FILE ${DEVKIT_SUBDIR_FILES})
        get_filename_component(DEVKIT_SUBDIR "${DEVKIT_SUBDIR_FILE}" DIRECTORY)
        # Not a build directory someone configured inside the source tree
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${DEVKIT_SUBDIR}/CMakeCache.txt")
            list(APPEND DEVKIT_SUBDIRS "${DEVKIT_SUBDIR}")
        endif()
    endforeach()
    list(SORT DEVKIT_SUBDIRS)
endif()

# Each subdirectory has its own variable scope: what one project sets
# (SYMBOLS, C_FLAGS, ...) does not reach the next. A subdirectory does inherit
# the variables of this directory, so DEVKIT_SUBDIRS is unset before it is
# read there.
set(DEVKIT_SUBDIRS_HERE ${DEVKIT_SUBDIRS})
unset(DEVKIT_SUBDIRS)
foreach(DEVKIT_SUBDIR ${DEVKIT_SUBDIRS_HERE})
    add_subdirectory("${DEVKIT_SUBDIR}")
endforeach()
