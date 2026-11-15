# Host unit tests (no ESP-IDF build, no hardware).
#
#   cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test --output-on-failure
#
# Each test_<name>/test_<name>.c includes the .c under test directly, so every
# test is one executable. Unity (MIT, v2.6.0) is vendored in test/unity, so no
# ESP-IDF environment is needed.
cmake_minimum_required(VERSION 3.16)
project(host_tests C)

enable_testing()

set(CMAKE_C_STANDARD 11)
add_compile_options(-Wall)
add_compile_definitions(UNITY_INCLUDE_DOUBLE)

set(UNITY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/unity)

add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(GLOB component_dirs LIST_DIRECTORIES true ${ROOT}/components/*)
set(include_dirs ${ROOT}/tools/host)
foreach(dir ${component_dirs})
  if(IS_DIRECTORY ${dir})
    list(APPEND include_dirs ${dir})
    if(IS_DIRECTORY ${dir}/include)
      list(APPEND include_dirs ${dir}/include)
    endif()
  endif()
endforeach()

file(GLOB test_dirs LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/test_*)
foreach(dir ${test_dirs})
  get_filename_component(name ${dir} NAME)
  add_executable(${name} ${dir}/${name}.c)
  target_include_directories(${name} PRIVATE ${include_dirs})
  target_link_libraries(${name} PRIVATE unity m)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
