# Copyright 2026 Timothy Place
#
# cat_af's battery, each image made by catenae_add_test_image() of catenae's
# cmake/catenae_testing.cmake: hosted, an image's tests are registered one by one; on the
# bare-metal legs each image is one CTest test judged on what it prints. The battery came from
# catenae's branch AEC at 4a3c42d (NOTICE.md), its images renamed cat_af_tests_*.

if(NOT CATENAE_BARE_METAL)
    find_package(Threads QUIET)
endif()

# The canceller: its stage, MuTap's lines, its bare core, its latch and rescues, and its design,
# over the cancellers' harness (support/cancellers) and rooms (fixtures/rooms). Its limit under an
# emulator is 1,800 s: the M55 ran it in 803 to 891 s on AEC (run 49677514739) and 778 s (job
# 153648156924), and a runner that ran its tests 1.57 times as long timed it out at 1,200 with
# 1,183 s done over 161 of them (job 153618835478).
catenae_add_test_image(cat_af_tests_canceller
    EMULATED_TIMEOUT 1800
    SOURCES
        test_canceller.cpp
        test_canceller_adaptation_loop.cpp
        test_canceller_closed_loop.cpp
        test_canceller_coupled.cpp
        test_canceller_design.cpp
        test_canceller_echo.cpp
        test_canceller_kalman_loop.cpp
        test_canceller_nlms.cpp
        test_canceller_pem.cpp
        test_canceller_preset.cpp
        test_canceller_prewhitening.cpp
        test_canceller_references.cpp
        test_canceller_rooms.cpp
        test_half_wave_decorrelator.cpp
        test_prewhitening.cpp)
target_link_libraries(cat_af_tests_canceller PRIVATE cat_af)
target_include_directories(cat_af_tests_canceller PRIVATE support fixtures)

# The loop and its guard: feedback_loop, the howl guard, the howl detector beside MuTap's carried into
# the battery (support/cancellers/howl_detector.h), the guarded canceller's statistics, the plate the
# battery writes from Dattorro's paper, a shift in the loop and several feeds.
catenae_add_test_image(cat_af_tests_feedback
    SOURCES
        test_canceller_decorrelation.cpp
        test_feedback_example.cpp
        test_feedback_feeds.cpp
        test_feedback_loop.cpp
        test_feedback_pauses.cpp
        test_howl_detector.cpp
        test_howl_guard.cpp
        test_howl_guard_loop.cpp
        test_howl_guard_statistics.cpp
        test_reverb_plate.cpp)
target_link_libraries(cat_af_tests_feedback PRIVATE cat_af)
target_include_directories(cat_af_tests_feedback PRIVATE support fixtures ../examples)

# The residual suppressor behind the canceller: its stage, its design, MuTap's two lines and its
# guard, and the ITU and G.168 rows.
catenae_add_test_image(cat_af_tests_suppressor
    SOURCES
        test_echo_example.cpp
        test_g168.cpp
        test_itu_doubletalk.cpp
        test_itu_dynamics.cpp
        test_itu_echo.cpp
        test_itu_float.cpp
        test_itu_signals.cpp
        test_residual_suppressor.cpp
        test_residual_suppressor_design.cpp
        test_suppressor_chain.cpp)
target_link_libraries(cat_af_tests_suppressor PRIVATE cat_af)
target_include_directories(cat_af_tests_suppressor PRIVATE support fixtures ../examples)

# The claims (CAT_AF_BUILD_CLAIMS, the claims job alone): each a median over seed sets, or an ITU or
# G.168 row at 48 and 16 kHz, built from the same sources as the canaries with CAT_AF_TEST_CLAIMS
# defined. The feedback claims are the closed loop's, the echo claims the open loop's and the
# suppressor's chain's.
if(CAT_AF_BUILD_CLAIMS)
    catenae_add_test_image(cat_af_tests_feedback_claims
        SOURCES
            test_canceller_adaptation_loop.cpp
            test_canceller_closed_loop.cpp
            test_canceller_decorrelation.cpp
            test_canceller_kalman_loop.cpp
            test_canceller_pem.cpp
            test_canceller_rooms.cpp
            test_feedback_feeds.cpp
            test_feedback_loop.cpp
            test_howl_guard_loop.cpp
            test_howl_guard_statistics.cpp
            test_reverb_plate.cpp
        LABELS claims
        TIMEOUT 900
        TEST_PREFIX claims.
        NOT_ON_SITE)
    target_link_libraries(cat_af_tests_feedback_claims PRIVATE cat_af)
    target_include_directories(cat_af_tests_feedback_claims PRIVATE support fixtures)
    target_compile_definitions(cat_af_tests_feedback_claims PRIVATE CAT_AF_TEST_CLAIMS=1)
    # The plate's, the shift's and the feeds' claims run their seed sets on up to four threads.
    if(Threads_FOUND)
        target_link_libraries(cat_af_tests_feedback_claims PRIVATE Threads::Threads)
    endif()
    catenae_add_test_image(cat_af_tests_echo_claims
        SOURCES
            test_canceller_echo.cpp
            test_canceller_preset.cpp
            test_g168.cpp
            test_itu_doubletalk.cpp
            test_itu_dynamics.cpp
            test_itu_echo.cpp
        LABELS claims
        TIMEOUT 900
        TEST_PREFIX claims.
        NOT_ON_SITE)
    target_link_libraries(cat_af_tests_echo_claims PRIVATE cat_af)
    target_include_directories(cat_af_tests_echo_claims PRIVATE support fixtures)
    target_compile_definitions(cat_af_tests_echo_claims PRIVATE CAT_AF_TEST_CLAIMS=1)
endif()

# What must not compile: the cases carried with the stages, over cat_af's own fixtures where a case
# takes a stage with a control.
catenae_add_compile_fail_cases(cat_af DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/compile_fail"
    INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LINK_LIBRARIES cat_af)

# What must and must not link: the compiled core's object at each level, into a probe of the
# canceller's designer at each level. At the other level the designer is missing, its name carrying
# the probe's level.
foreach(_level IN ITEMS boundary audit)
    add_library(cat_af_at_${_level} OBJECT EXCLUDE_FROM_ALL ${CAT_AF_SOURCES})
    target_link_libraries(cat_af_at_${_level} PRIVATE catenae_link_headers_${_level} cat_af_headers
                                                      catenae::library_warnings catenae::no_exceptions
                                                      catenae::contraction)
endforeach()
foreach(_object IN ITEMS boundary audit)
    foreach(_image IN ITEMS boundary audit)
        set(_expect)
        if(NOT _object STREQUAL _image)
            # GNU ld, lld and ld64 print the demangled name, MSVC's linker the decorated one too.
            set(_expect EXPECT "cat_af::${_image}::detail::canceller_designed|canceller_designed@detail@${_image}@cat_af")
        endif()
        catenae_add_link_case(cat_af_link_${_object}_into_${_image}
                              SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/link/calls_designer.cpp" LEVEL ${_image}
                              LINK_LIBRARIES cat_af_headers cat_af_at_${_object} ${_expect}
                              NAME link.cat_af.${_object}_into_${_image})
    endforeach()
endforeach()
