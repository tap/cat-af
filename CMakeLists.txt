# Copyright 2026 Timothy Place
#
# cat-af's build: the library over catenae's targets, catenae taken from a checkout at the pin
# (cmake/cat_af_catenae.cmake), and its battery made with the test support catenae offers
# (catenae's cmake/catenae_testing.cmake): three images, the compile-fail cases and the link cases
# at the two check levels, and the claims' two images where CAT_AF_BUILD_CLAIMS asks for them; the
# examples' programs; and its C ABI, under the prefix cat_af_c_.
cmake_minimum_required(VERSION 3.25)
project(cat_af VERSION 0.0.0 LANGUAGES CXX)

option(CAT_AF_BUILD_TESTS "Build cat-af's battery" ${PROJECT_IS_TOP_LEVEL})
option(CAT_AF_BUILD_CLAIMS "Build the claims' images, medians over seed sets, for the claims job (label claims)" OFF)
option(CAT_AF_BUILD_BENCH "Build the ratchet's workloads of the cancellers (bench/)" OFF)
option(CAT_AF_BUILD_EXAMPLES "Build the examples, echo and feedback" ${PROJECT_IS_TOP_LEVEL})
option(CAT_AF_BUILD_CAPI "Build the C ABI from capi/cat_af_manifest.h, and its shared target on a host"
       ${PROJECT_IS_TOP_LEVEL})

# The standard and the flags, as catenae's own build has them: no exceptions and no RTTI anywhere,
# the test framework included.
if(PROJECT_IS_TOP_LEVEL)
    set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard: 17, 20 or 23")
    set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(MSVC)
        string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/EHs-c-;/GR->")
        add_compile_definitions(_HAS_EXCEPTIONS=0)
    else()
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")
    endif()
endif()

include(cmake/cat_af_catenae.cmake)

if(CAT_AF_BUILD_CLAIMS AND (NOT CAT_AF_BUILD_TESTS OR CMAKE_CROSSCOMPILING))
    message(FATAL_ERROR "CAT_AF_BUILD_CLAIMS builds the claims images on a host, beside the battery: "
                        "configure with CAT_AF_BUILD_TESTS on and no cross toolchain")
endif()

# The library: its headers, and the kernels and designers compiled once.
add_library(cat_af_headers INTERFACE)
target_include_directories(cat_af_headers INTERFACE "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>")

set(CAT_AF_SOURCES
    ${PROJECT_SOURCE_DIR}/src/canceller.cpp
    ${PROJECT_SOURCE_DIR}/src/canceller_design.cpp
    ${PROJECT_SOURCE_DIR}/src/howl_detector.cpp
    ${PROJECT_SOURCE_DIR}/src/prewhitening.cpp
    ${PROJECT_SOURCE_DIR}/src/residual_suppressor.cpp
    ${PROJECT_SOURCE_DIR}/src/residual_suppressor_design.cpp)
add_library(cat_af STATIC ${CAT_AF_SOURCES})
add_library(cat_af::cat_af ALIAS cat_af)
target_link_libraries(cat_af PUBLIC catenae::catenae cat_af_headers
                             PRIVATE catenae::library_warnings catenae::no_exceptions catenae::contraction)
if(NOT MSVC)
    target_compile_options(cat_af PRIVATE -ffunction-sections -fdata-sections)
endif()

if(CAT_AF_BUILD_TESTS OR CAT_AF_BUILD_EXAMPLES OR CAT_AF_BUILD_BENCH)
    enable_testing()
endif()
if(CAT_AF_BUILD_TESTS)
    add_subdirectory(tests)
endif()
if(CAT_AF_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(CAT_AF_BUILD_CAPI)
    add_subdirectory(capi)
endif()
if(CAT_AF_BUILD_BENCH)
    add_subdirectory(bench)
endif()

# Every hosted battery image, built by one target, cat_af_test_images, and listed one path to a line
# in cat_af_test_images.txt: the site's requirement pages report the results of the tests that cite
# them, whichever image holds them (catenae's scripts/build_site.sh, the docs job), as catenae's own.
get_property(_cat_af_images GLOBAL PROPERTY CATENAE_TEST_IMAGES)
if(_cat_af_images AND NOT CMAKE_CROSSCOMPILING)
    add_custom_target(cat_af_test_images)
    add_dependencies(cat_af_test_images ${_cat_af_images})
    set(_cat_af_paths "")
    foreach(_image IN LISTS _cat_af_images)
        string(APPEND _cat_af_paths "$<TARGET_FILE:${_image}>\n")
    endforeach()
    get_property(_cat_af_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(_cat_af_multi_config)
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/cat_af_test_images.txt" CONTENT "${_cat_af_paths}")
    else()
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cat_af_test_images.txt" CONTENT "${_cat_af_paths}")
    endif()
endif()
