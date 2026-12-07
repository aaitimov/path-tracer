include(doctest)

add_executable(unit_tests
  main.cpp
  brdf_test.cpp
  camera_test.cpp
  image_test.cpp
  cli_test.cpp
  light_test.cpp
  material_registry_test.cpp
  mirror_spheres_test.cpp
  misc_test.cpp
  obj_test.cpp
  render_test.cpp
  scene_file_test.cpp
  sphere_test.cpp
  sample_test.cpp
  triangle_test.cpp
  vec3_test.cpp
)
target_link_libraries(unit_tests PRIVATE pathtracer_core doctest::doctest)

doctest_discover_tests(unit_tests)
