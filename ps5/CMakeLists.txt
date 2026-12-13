cmake_minimum_required(VERSION 3.20)
project(Claw2PS5 C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(GEN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/gen")
file(GLOB CLAW2_GEN_SOURCES "${GEN_DIR}/Claw2_*.c")

set(HOST_SOURCES
    src/main.c
    src/ps5_storage.c
    src/wasm_rt_impl_ps5.c
    src/emscripten_eh.c
    src/wasi_posix.c
    src/emscripten_core.c
    src/emscripten_gl_stubs.c
    src/claw_shaders.c
    src/audio_shim.c
    src/input_shim.c
    src/asm_consts.c
)

add_library(claw2_gen STATIC ${CLAW2_GEN_SOURCES})
if(PS5)
    target_include_directories(claw2_gen PUBLIC "${GEN_DIR}")
    target_compile_options(claw2_gen PRIVATE -O3 -march=znver2 -flto=thin -fno-math-errno -ffp-contract=fast -fomit-frame-pointer -funroll-loops -DWASM_RT_USE_STACK_DEPTH_COUNT=0 -w)
else()
    target_include_directories(claw2_gen PUBLIC "${GEN_DIR}" /usr/include)
    target_compile_options(claw2_gen PRIVATE -O2 -w)
endif()

if(PS5)
    add_executable(claw2-ps5
        ${HOST_SOURCES}
        src/ps5_radv_shims.c
        src/ps5_vulkan.c
        src/ps5_ext_input.c
    )
    target_include_directories(claw2-ps5 PRIVATE
        "${GEN_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime"
        "${CMAKE_CURRENT_SOURCE_DIR}/.deps/ps5/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/.deps/ps5/include/SDL2"
    )
    target_link_libraries(claw2-ps5 PRIVATE
        claw2_gen
        "${CMAKE_CURRENT_SOURCE_DIR}/.deps/ps5/lib/radv-local.o"
        SDL2
        m
    )
    target_compile_options(claw2-ps5 PRIVATE -O3 -march=znver2 -fno-math-errno -ffp-contract=fast -fomit-frame-pointer -Wall -Wextra -Wno-unused-parameter)
else()
    find_package(SDL2 REQUIRED)
    add_executable(claw2-host ${HOST_SOURCES})
    target_include_directories(claw2-host PRIVATE
        "${GEN_DIR}"
        ${SDL2_INCLUDE_DIRS}
        /usr/include
    )
    target_link_libraries(claw2-host PRIVATE
        claw2_gen
        ${SDL2_LIBRARIES}
        m
    )
    target_compile_options(claw2-host PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter)
endif()
