# Copyright 2026 Timothy Place
#
# The examples: seconds of a call and of a loop at 16 and 48 kHz, every hop adapted, each a CTest
# test that passes on the line it prints last. Hosted only: under emulation a soft-float core takes
# many minutes over them, and the bare-metal legs run the cancellers in their batteries. Under
# Hexagon's QEMU they have the emulated battery's 600 s.

if(NOT CATENAE_BARE_METAL)
    foreach(_example IN ITEMS echo feedback)
        add_executable(cat_af_example_${_example} ${_example}.cpp)
        target_link_libraries(cat_af_example_${_example} PRIVATE cat_af catenae::trap_handler catenae::test_warnings)
        target_include_directories(cat_af_example_${_example} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME example.${_example} COMMAND cat_af_example_${_example})
        set_tests_properties(example.${_example} PROPERTIES PASS_REGULAR_EXPRESSION "CAT_AF_EXAMPLE_DONE ok=1"
                                                            TIMEOUT 120)
        if(CMAKE_CROSSCOMPILING)
            set_tests_properties(example.${_example} PROPERTIES TIMEOUT 600)
        endif()
    endforeach()
endif()
