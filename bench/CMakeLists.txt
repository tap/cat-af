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

# --- The size and stack probes -----------------------------------------------------------
# cat_af_probe_<set> (sizes, from its map) and cat_af_stack_<set> (the stack painted and bounded),
# built as catenae's are and measured by catenae's scripts/ceilings.py --root over this tree's
# workshop.toml, whose [ceilings.probes] names the sets and their calls; their roots are in
# cat_af_probe. Both libraries are compiled with the frames and the call graphs GCC writes, which
# the static worst path reads (bare-metal GCC only, as catenae's: clang has no -fcallgraph-info).
if(CMAKE_SYSTEM_NAME STREQUAL "Generic" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(_cat_af_stack_info -fstack-usage -fcallgraph-info=su)
    target_compile_options(cat_af PRIVATE ${_cat_af_stack_info})
    target_compile_options(catenae PRIVATE ${_cat_af_stack_info})
endif()

function(cat_af_add_probe set source)
    set(_size cat_af_probe_${set})
    add_executable(${_size} ${source})
    target_compile_definitions(${_size} PRIVATE CATENAE_PROBE_STACK=0)
    target_link_libraries(${_size} PRIVATE cat_af_bench_support catenae::trap_handler)
    target_link_options(${_size} PRIVATE "LINKER:-Map=$<TARGET_FILE:${_size}>.map")

    set(_stack cat_af_stack_${set})
    add_executable(${_stack} ${source})
    target_compile_definitions(${_stack} PRIVATE CATENAE_PROBE_STACK=1)
    target_compile_options(${_stack} PRIVATE ${_cat_af_stack_info})
    target_link_libraries(${_stack} PRIVATE cat_af_bench_support catenae::trap_handler)
endfunction()

# The canceller's designer, which works in float, and the stage running what it made, by each core;
# and the two sides' audio paths from the examples' tables: the echo side's canceller and suppressor
# at 16 kHz, and the feedback side's guarded canceller in a loop with its soundcheck. Each links the
# handler, as the battery's images do: a canceller's path is checked at the boundary.
cat_af_add_probe(canceller probe/canceller_probe.cpp)
cat_af_add_probe(echo probe/echo_probe.cpp)
cat_af_add_probe(feedback probe/feedback_probe.cpp)

# --- The link-stage gate -----------------------------------------------------------------
# catenae's scripts/link_gate.py over each probe: an image of the float profile that links a
# software-double or double-libm routine is refused, the designer's included, since it works in
# float. On the Arm legs alone, as catenae's: where the FPU has double precision (the M55) a double
# product is an instruction and no routine, which the gate cannot see. CTest runs them in the Bench
# job, -L link_gate.
if(CMAKE_SYSTEM_NAME STREQUAL "Generic" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(_gate IN ITEMS canceller:Canceller echo:Echo feedback:Feedback)
        string(REPLACE ":" ";" _parts "${_gate}")
        list(GET _parts 0 _set)
        list(GET _parts 1 _name)
        add_test(NAME link_gate.${_name}ImageHasNoSoftwareDouble
                 COMMAND ${Python3_EXECUTABLE} "${_cat_af_catenae_root}/scripts/link_gate.py"
                         $<TARGET_FILE:cat_af_probe_${_set}>)
    endforeach()
    # The second gate, no heap: neither compiled library and no probe's translation unit references
    # an allocator, read from the symbols each leaves undefined.
    set(_probe_objects)
    foreach(_set IN ITEMS canceller echo feedback)
        list(APPEND _probe_objects $<TARGET_OBJECTS:cat_af_probe_${_set}>)
    endforeach()
    add_test(NAME link_gate.LibrariesAndProbesReferenceNoAllocator
             COMMAND ${Python3_EXECUTABLE} "${_cat_af_catenae_root}/scripts/link_gate.py" --allocators
                     --nm ${CMAKE_NM} $<TARGET_FILE:cat_af> $<TARGET_FILE:catenae> ${_probe_objects})
    get_property(_gate_tests DIRECTORY PROPERTY TESTS)
    list(FILTER _gate_tests INCLUDE REGEX "^link_gate[.]")
    set_tests_properties(${_gate_tests} PROPERTIES LABELS link_gate)
endif()
