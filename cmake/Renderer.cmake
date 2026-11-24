# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - the renderer (phase 5) and fakkview, the program suite T5
# drives.
#
#   fakkrenderer   static library: the shared front end (engine/renderer),
#                  the Vulkan back end (engine/renderer_vk) and, on macOS, the
#                  Metal back end (engine/renderer_mtl)
#   fakkview       the engine, the window and the renderer, with commands to
#                  load maps and models and take screenshots
#
# Vulkan is reached through the loader SDL opens at run time (MoltenVK on
# macOS): only the pinned Khronos headers (vendor/vulkan-headers) are needed
# to build. The GLSL is compiled to SPIR-V by glslangValidator and checked by
# spirv-val (T5.11) at build time (cmake/spirv.cmake).

find_program(FAKK2_GLSLANG glslangValidator REQUIRED)
find_program(FAKK2_SPIRV_VAL spirv-val)
if(NOT FAKK2_SPIRV_VAL)
    message(WARNING "spirv-val not found: SPIR-V modules are compiled but not validated (T5.11)")
    set(FAKK2_SPIRV_VAL "")
endif()

set(FAKK2_SPIRV_DIR "${CMAKE_BINARY_DIR}/spirv")
file(GLOB FAKK2_GLSL_SOURCES CONFIGURE_DEPENDS
    engine/renderer_vk/shaders/*.vert engine/renderer_vk/shaders/*.frag engine/renderer_vk/shaders/*.tmpl)
add_custom_command(
    OUTPUT "${FAKK2_SPIRV_DIR}/shaders/spirv/shader_data.c" "${FAKK2_SPIRV_DIR}/shaders/spirv/modules.stamp"
    COMMAND "${CMAKE_COMMAND}" -DGLSLANG=${FAKK2_GLSLANG} "-DSPIRV_VAL=${FAKK2_SPIRV_VAL}"
            -DSRC=${CMAKE_SOURCE_DIR}/engine/renderer_vk/shaders -DOUT=${FAKK2_SPIRV_DIR}/shaders/spirv
            -P ${CMAKE_SOURCE_DIR}/cmake/spirv.cmake
    DEPENDS ${FAKK2_GLSL_SOURCES} engine/renderer_vk/shaders/variants.txt cmake/spirv.cmake
    COMMENT "Compiling the renderer's GLSL to SPIR-V and validating it")
add_custom_target(fakkspirv DEPENDS "${FAKK2_SPIRV_DIR}/shaders/spirv/shader_data.c")

file(GLOB FAKK2_RENDERER_SOURCES CONFIGURE_DEPENDS
    engine/renderer/*.c engine/renderer/*.cpp engine/renderer_vk/*.c)
add_library(fakkrenderer STATIC ${FAKK2_RENDERER_SOURCES})
add_dependencies(fakkrenderer fakkspirv)
target_include_directories(fakkrenderer PUBLIC engine/renderer)
target_include_directories(fakkrenderer PRIVATE engine/qcommon "${FAKK2_SPIRV_DIR}")
target_include_directories(fakkrenderer SYSTEM PRIVATE vendor/vulkan-headers/include)
target_compile_definitions(fakkrenderer PRIVATE VK_NO_PROTOTYPES)
target_link_libraries(fakkrenderer PRIVATE fakkformats)
fakk2_engine_warnings(fakkrenderer)
if(WIN32)
    target_compile_definitions(fakkrenderer PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The engine side of the interface (engine/client) and the program.
add_executable(fakkview tools/fakkview/fakkview.c engine/client/cl_renderer.c tools/sdlsmoke/client_seam.c)
target_include_directories(fakkview PRIVATE engine/client)
target_include_directories(fakkview SYSTEM PRIVATE vendor/vulkan-headers/include)
target_link_libraries(fakkview PRIVATE fakkrenderer)
fakk2_link_engine(fakkview fakksdl)
fakk2_engine_warnings(fakkview)
