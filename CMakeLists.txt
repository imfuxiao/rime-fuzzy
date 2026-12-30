cmake_minimum_required(VERSION 3.16)
project(rime-fuzzy LANGUAGES C CXX)

option(BUILD_FUZZY_TESTS "Build fuzzy-pinyin deploy plugin tests" ${BUILD_TEST})

add_library(rime-fuzzy-objs OBJECT
  src/fuzzy_rules.cc
  src/fuzzy_module.cc
)
target_compile_features(rime-fuzzy-objs PRIVATE cxx_std_17)
target_include_directories(rime-fuzzy-objs
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(NOT WIN32)
  target_compile_options(rime-fuzzy-objs PRIVATE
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
  target_compile_definitions(rime-fuzzy-objs PRIVATE RIME_EXPORTS)
endif()
if(BUILD_SHARED_LIBS)
  set_target_properties(rime-fuzzy-objs
    PROPERTIES
    POSITION_INDEPENDENT_CODE ON)
endif()

set(fuzzy_deps ${rime_library})
if(BUILD_SEPARATE_LIBS)
  list(APPEND fuzzy_deps ${rime_dict_library})
endif()

set(plugin_name rime-fuzzy PARENT_SCOPE)
set(plugin_objs $<TARGET_OBJECTS:rime-fuzzy-objs> PARENT_SCOPE)
set(plugin_deps ${fuzzy_deps} PARENT_SCOPE)
set(plugin_modules fuzzy PARENT_SCOPE)

if(BUILD_FUZZY_TESTS AND BUILD_TEST)
  add_subdirectory(test)
endif()
