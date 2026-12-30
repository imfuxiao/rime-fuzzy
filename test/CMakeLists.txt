enable_language(C)

set(fuzzy_test_impl "")
if(NOT BUILD_MERGED_PLUGINS)
  set(fuzzy_test_impl
    ../src/fuzzy_rules.cc
    ../src/fuzzy_module.cc
  )
endif()

add_executable(fuzzy_tests
  fuzzy_deploy_test.cc
  ${fuzzy_test_impl}
)
target_compile_features(fuzzy_tests PRIVATE cxx_std_17)
target_include_directories(fuzzy_tests PRIVATE ../src)
if(NOT WIN32)
  target_compile_options(fuzzy_tests PRIVATE
    -Wall
    -Wextra
    -Wundef
    -Wnon-virtual-dtor
    -Woverloaded-virtual
    -Werror=return-type
    -Werror=implicit-fallthrough
    -Werror=format=2
    -Werror=delete-non-virtual-dtor
  )
endif()
if(WIN32 AND BUILD_SHARED_LIBS AND BUILD_MERGED_PLUGINS)
  target_compile_definitions(fuzzy_tests PRIVATE RIME_IMPORTS)
endif()

set(fuzzy_test_libs
  GTest::gtest
  ${rime_library}
)
if(BUILD_SEPARATE_LIBS)
  list(APPEND fuzzy_test_libs ${rime_dict_library})
endif()
target_link_libraries(fuzzy_tests PRIVATE ${fuzzy_test_libs})

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sandbox-unit")
add_test(NAME fuzzy.unit COMMAND fuzzy_tests)
set_tests_properties(fuzzy.unit PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sandbox-unit")

if(BUILD_MERGED_PLUGINS OR ENABLE_EXTERNAL_PLUGINS)
  add_executable(fuzzy_module_smoke module_smoke.cc)
  target_compile_features(fuzzy_module_smoke PRIVATE cxx_std_17)
  target_include_directories(fuzzy_module_smoke PRIVATE ../src)
  target_link_libraries(fuzzy_module_smoke PRIVATE ${rime_library})

  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sandbox-module")
  if(BUILD_MERGED_PLUGINS)
    set(fuzzy_module_test_name fuzzy.module_static)
  else()
    set(fuzzy_module_test_name fuzzy.module_dynamic)
  endif()
  add_test(NAME ${fuzzy_module_test_name} COMMAND fuzzy_module_smoke)
  set_tests_properties(${fuzzy_module_test_name} PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sandbox-module")
endif()

add_executable(fuzzy_c11_check c11_api_check.c)
set_target_properties(fuzzy_c11_check PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
)
target_include_directories(fuzzy_c11_check PRIVATE ../src)
if(NOT WIN32)
  target_compile_options(fuzzy_c11_check PRIVATE -Wall -Wextra -Wundef -Werror)
endif()
target_link_libraries(fuzzy_c11_check PRIVATE ${rime_library})
add_test(NAME fuzzy.c11_api COMMAND fuzzy_c11_check)
