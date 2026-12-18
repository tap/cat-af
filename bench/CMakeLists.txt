# Copyright 2026 Timothy Place
#
# The ratchet's workloads of the cancellers (CAT_AF_BUILD_BENCH), one binary per scenario,
# cat_af_icount_<scenario>, counted by catenae's scripts/icount.py on catenae's six keys and gated
# against bench/baselines.json (.github/workflows/bench.yml, bench/README.md). Each speaks
# icount.py's protocol: the counted region is catenae_host_counted() on the host, and the run ends
# on its CATENAE_ICOUNT_DONE line.
if(CATENAE_CHECKS STREQUAL "audit")
    message(FATAL_ERROR "cat_af's bench is built at boundary only, as catenae's is: its counts are the shipping level's")
endif()

# catenae's probe header, the call markers, from the checkout that holds catenae's target; and the
# examples' tables, which each scenario's design is a constant of.
get_target_property(_cat_af_catenae_root catenae SOURCE_DIR)

add_library(cat_af_bench_support INTERFACE)
target_include_directories(cat_af_bench_support INTERFACE "${_cat_af_catenae_root}/tools/probe"
                                                          "${PROJECT_SOURCE_DIR}/examples")
target_link_libraries(cat_af_bench_support INTERFACE cat_af catenae::test_warnings)

function(cat_af_add_icount scenario source)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "DEFINITIONS")
    set(_target cat_af_icount_${scenario})
    add_executable(${_target} ${source})
    target_compile_definitions(${_target} PRIVATE ${arg_DEFINITIONS})
    target_link_libraries(${_target} PRIVATE cat_af_bench_support)
endfunction()

# The prewhitened canceller: the speech cascade and the plain predictor alone, the Kalman core at
# hop 64, whose difference is the pitch search's cost (docs/design/cancellers.md 10.1).
cat_af_add_icount(canceller_speech_f32 icount/canceller_main.cpp DEFINITIONS CAT_AF_CANCELLER_KIND=0)
cat_af_add_icount(canceller_lpc_f32 icount/canceller_main.cpp DEFINITIONS CAT_AF_CANCELLER_KIND=1)

# The echo side's canceller, suppressor and chain at 48 and 16 kHz, the NLMS and coupled cores, and
# the feedback canceller on the speech cascade and the warped predictor, its detector and its guard at
# hops of 256 and 64, and the loop, each design a constant of examples/echo_tables.h or
# examples/feedback_tables.h (docs/design/cancellers.md 12.9).
foreach(_kind IN ITEMS canceller_echo_48k_f32:0 canceller_echo_16k_f32:1 canceller_nlms_48k_f32:2
                       canceller_coupled_48k_f32:3 suppressor_48k_f32:4 suppressor_16k_f32:5 echo_chain_48k_f32:6
                       echo_chain_16k_f32:7 afc_speech_256_f32:8 afc_speech_64_f32:9 afc_warped_256_f32:10
                       afc_warped_64_f32:11 howl_detector_256_f32:12 howl_detector_64_f32:13 afc_guard_256_f32:14
                       afc_guard_64_f32:15 feedback_loop_64_f32:16)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    cat_af_add_icount(${_kname} icount/cancellers_main.cpp DEFINITIONS CAT_AF_CANCELLERS_KIND=${_kid})
endforeach()
