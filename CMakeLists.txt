cmake_minimum_required(VERSION 3.25)
project(specula CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(specula_core STATIC
  engine/src/alu.cpp
  engine/src/assembler.cpp
  engine/src/interpreter.cpp
  engine/src/isa.cpp
  engine/src/json.cpp
  engine/src/memory.cpp
  engine/src/pipeline.cpp
  engine/src/predictor.cpp
  engine/src/session.cpp
  engine/src/types.cpp
  engine/src/version.cpp)
target_include_directories(specula_core PUBLIC engine/include)
target_compile_options(specula_core PUBLIC -Wall -Wextra -Wpedantic -Wconversion -Werror)

if(EMSCRIPTEN)
  add_executable(specula_wasm wasm/bindings.cpp)
  target_link_libraries(specula_wasm PRIVATE specula_core)
  set_target_properties(specula_wasm PROPERTIES OUTPUT_NAME specula SUFFIX ".mjs")
  target_link_options(specula_wasm PRIVATE
    -lembind -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node
    -sSINGLE_FILE=1 -sSINGLE_FILE_BINARY_ENCODE=0
    -sALLOW_MEMORY_GROWTH=1 -sFILESYSTEM=0)
else()
  option(SPECULA_SANITIZE "Address and undefined-behavior sanitizers" OFF)
  if(SPECULA_SANITIZE)
    target_compile_options(specula_core PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=all)
    target_link_options(specula_core PUBLIC -fsanitize=address,undefined)
  endif()
  add_executable(specula cli/main.cpp)
  target_link_libraries(specula PRIVATE specula_core)
  enable_testing()
  file(GLOB TEST_SOURCES CONFIGURE_DEPENDS engine/tests/*.cpp)
  add_executable(specula_tests ${TEST_SOURCES})
  target_include_directories(specula_tests SYSTEM PRIVATE third_party/doctest)
  target_link_libraries(specula_tests PRIVATE specula_core)
  add_test(NAME unit COMMAND specula_tests)
endif()
