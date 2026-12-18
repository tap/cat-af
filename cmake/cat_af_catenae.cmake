# Copyright 2026 Timothy Place
#
# catenae, which cat-af is written on, from a checkout at the commit catenae.pin names
# (PLAN.md, A4, as catedyn's is). No submodule and no FetchContent:
#
#   - a project that includes cat-af and already has catenae's target keeps its own, and nothing
#     else is looked for;
#   - otherwise the checkout is CAT_AF_CATENAE_ROOT, by default ../catenae beside this tree
#     (scripts/fetch_catenae.sh puts one there at the pin), added as a subdirectory with its test
#     support where cat-af builds its battery;
#   - configure stops when the checkout is not at the pin, unless CAT_AF_CHECK_PIN is off (for
#     work on both trees at once, and the nightly against catenae's main).
#
# catenae's own options pass through as they are: CATENAE_CHECKS, CATENAE_FLUSH_TO_ZERO, the FFT
# back ends and the cross toolchains (cmake/ and platform/ of the checkout).

file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../catenae.pin" _cat_af_pin LIMIT_COUNT 1)
set(CAT_AF_CATENAE_PIN "${_cat_af_pin}" CACHE INTERNAL "the commit of catenae cat-af is built on")

if(TARGET catenae::catenae)
    message(STATUS "cat_af: catenae is the including project's")
    return()
endif()

set(CAT_AF_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../catenae" CACHE PATH
    "the catenae checkout cat-af is built on (scripts/fetch_catenae.sh makes one at the pin)")
option(CAT_AF_CHECK_PIN "Stop at configure when the catenae checkout is not at catenae.pin" ON)
get_filename_component(CAT_AF_CATENAE_ROOT "${CAT_AF_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${CAT_AF_CATENAE_ROOT}/include/catenae/stage.h")
    message(FATAL_ERROR "cat_af: no catenae checkout at '${CAT_AF_CATENAE_ROOT}': run scripts/fetch_catenae.sh, "
                        "or name one with -DCAT_AF_CATENAE_ROOT=DIR")
endif()

find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${CAT_AF_CATENAE_ROOT}" rev-parse HEAD
                    OUTPUT_VARIABLE _cat_af_at OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _cat_af_git)
endif()
if(NOT _cat_af_git EQUAL 0)
    set(_cat_af_at "unknown (not a git checkout)")
endif()
if(NOT _cat_af_at STREQUAL CAT_AF_CATENAE_PIN)
    if(CAT_AF_CHECK_PIN)
        message(FATAL_ERROR "cat_af: catenae at '${CAT_AF_CATENAE_ROOT}' is at ${_cat_af_at}, not at the pin "
                            "${CAT_AF_CATENAE_PIN} (catenae.pin). Check it out there (scripts/fetch_catenae.sh), "
                            "or configure with -DCAT_AF_CHECK_PIN=OFF to build on it as it is.")
    endif()
    message(WARNING "cat_af: catenae is at ${_cat_af_at}, not at the pin ${CAT_AF_CATENAE_PIN}: CAT_AF_CHECK_PIN is off")
else()
    message(STATUS "cat_af: catenae at the pin, ${CAT_AF_CATENAE_PIN}")
endif()

# catenae's test support where cat-af's battery is built, and its warnings as errors, as cat-af
# holds itself to them.
if(CAT_AF_BUILD_TESTS)
    set(CATENAE_TEST_SUPPORT ON CACHE BOOL "" FORCE)
endif()
set(CATENAE_WERROR ON CACHE BOOL "" FORCE)
add_subdirectory("${CAT_AF_CATENAE_ROOT}" catenae)
