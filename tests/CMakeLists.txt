include(doctest)

add_executable(unit_tests
  main.cpp
  bsdf_test.cpp
  bvh_test.cpp
  camera_test.cpp
  image_test.cpp
  cli_test.cpp
  denoise_test.cpp
  gltf_test.cpp
  gpu_test.cpp
  light_test.cpp
  material_registry_test.cpp
  mirror_spheres_test.cpp
  misc_test.cpp
  obj_test.cpp
  orbit_camera_test.cpp
  render_test.cpp
  scene_file_test.cpp
  scenes_test.cpp
  sphere_test.cpp
  texture_test.cpp
  sample_test.cpp
  test_random.cpp
  triangle_test.cpp
  vec3_test.cpp
  view_controller_test.cpp
)
target_link_libraries(unit_tests PRIVATE pathtracer_core doctest::doctest)
# Before doctest_discover_tests below, which runs the tests when they are built.
pt_copy_oidn_dlls(unit_tests)
# Where the tests find the scene files, whatever the working directory.
target_compile_definitions(unit_tests PRIVATE PT_SCENES_DIR="${CMAKE_SOURCE_DIR}/scenes")

doctest_discover_tests(unit_tests)
