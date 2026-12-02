# Mayhem fuzz/selftest build for chatllm.cpp. Additive: it reads upstream's own CMakeLists.txt for the
# `core_files` list (so new upstream model files are picked up automatically) and builds those sources
# as a static library, which the harnesses link. Upstream only builds `main`/`libchatllm` (shared).
cmake_minimum_required(VERSION 3.14)
project(chatllm_mayhem C CXX)
set(CMAKE_CXX_STANDARD 20)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

option(MAYHEM_FUZZ "build the fuzz harnesses (else only the selftest)" ON)
set(FUZZ_ENGINE "-fsanitize=fuzzer" CACHE STRING "libFuzzer link flag")
set(STANDALONE_MAIN_OBJ "" CACHE FILEPATH "compiled StandaloneFuzzTargetMain.o")
set(LSAN_OFF_SRC ${CMAKE_CURRENT_SOURCE_DIR}/lsan_off.cc)

include_directories(${ROOT}/src ${ROOT}/ggml/include/ggml ${ROOT}/ggml/src)

if (NOT MAYHEM_FUZZ)
    # Functional selftest: the parsers that need no ggml (JSON.h, unicode, vector store).
    add_executable(chatllm_selftest selftest/selftest.cpp
        ${ROOT}/src/unicode.cpp ${ROOT}/src/unicode-data.cpp ${ROOT}/src/vectorstore.cpp)
    return()
endif()

# upstream's core source list
file(READ ${ROOT}/CMakeLists.txt UPSTREAM_CMAKE)
string(REGEX MATCH "set\\(core_files([^)]*)\\)" _m "${UPSTREAM_CMAKE}")
string(REGEX REPLACE "[ \t\r\n]+" ";" _core "${CMAKE_MATCH_1}")
set(CORE_SRCS "")
foreach(f ${_core})
    if (NOT f STREQUAL "")
        list(APPEND CORE_SRCS ${ROOT}/${f})
    endif()
endforeach()
list(LENGTH CORE_SRCS _n)
if (_n LESS 10)
    message(FATAL_ERROR "could not parse core_files from upstream CMakeLists.txt")
endif()

set(GGML_LLAMAFILE ON CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/ggml ggml)

# same composition as upstream's `libchatllm` target (src/main.cpp built as the C API, no main())
add_library(chatllm_core STATIC ${ROOT}/src/main.cpp ${CORE_SRCS})
target_compile_definitions(chatllm_core PUBLIC CHATLLM_SHARED_LIB)
target_link_libraries(chatllm_core PUBLIC ggml)
# UBSan `enum` relaxed for the chatllm core only: the loaders cast raw file integers straight to
# enums (model_type -> ModelType in src/models.cpp, the u8 token type -> token_type in
# src/tokenizer.cpp) and then switch/compare on them with a default branch, so `-fsanitize=enum`
# fires on nearly every malformed file. ASan and every other UBSan check stay halting.
target_compile_options(chatllm_core PRIVATE -fno-sanitize=enum)

set(HARNESSES fuzz_model_inspect fuzz_model_load fuzz_tokenizer fuzz_vectorstore fuzz_json fuzz_unicode)
foreach(h ${HARNESSES})
    add_executable(${h} harnesses/${h}.cpp ${LSAN_OFF_SRC})
    target_link_libraries(${h} PRIVATE chatllm_core)
    target_link_options(${h} PRIVATE ${FUZZ_ENGINE})
    add_executable(${h}-standalone harnesses/${h}.cpp ${LSAN_OFF_SRC} ${STANDALONE_MAIN_OBJ})
    target_link_libraries(${h}-standalone PRIVATE chatllm_core)
endforeach()
