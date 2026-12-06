include(doctest)

add_executable(unit_tests
  main.cpp
  smoke_test.cpp
)
target_link_libraries(unit_tests PRIVATE pathtracer_core doctest::doctest)

doctest_discover_tests(unit_tests)
