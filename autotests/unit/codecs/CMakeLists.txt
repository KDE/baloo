MACRO(BALOO_CODECS_AUTO_TESTS)
  FOREACH(_testname ${ARGN})
    ecm_add_test(${_testname}.cpp
        ../../../src/engine/enginedebug.cpp
        TEST_NAME ${_testname}
        LINK_LIBRARIES Qt6::Test KF6::BalooCodecs
    )
  ENDFOREACH()
ENDMACRO()

baloo_codecs_auto_tests(
    doctermscodectest
    postingcodectest
)

add_executable(positioncodectest_bin
    positioncodectest.cpp
)
target_link_libraries(positioncodectest_bin
    Qt6::Test
    KF6::BalooCodecs
)
ecm_mark_as_test(positioncodectest_bin)

# Run the benchmarks with just 1 iteration during CI, so we known it works
add_test(NAME positioncodectest COMMAND positioncodectest_bin "-iterations" "1")
