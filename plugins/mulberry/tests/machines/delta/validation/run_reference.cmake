# ctest: the C++ core writes its dump, then delta_reference.py recomputes the case independently
# (gate -100 dB) and checks that decoding at write equals decoding at read (--selftest).
#   -DTESTS=<MulberryTests_delta> -DPYTHON=<python3> -DSCRIPT=<delta_reference.py> -DDUMP_DIR=<dir>
file(MAKE_DIRECTORY "${DUMP_DIR}")
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "MULBERRY_DUMP_DIR=${DUMP_DIR}" "${TESTS}" "*Python reference*"
                RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "MulberryTests_delta failed writing the dump")
endif()
foreach(arguments "${DUMP_DIR}" "--selftest")
    execute_process(COMMAND "${PYTHON}" "${SCRIPT}" ${arguments} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "delta_reference.py ${arguments} failed")
    endif()
endforeach()
