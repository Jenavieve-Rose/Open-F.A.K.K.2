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

# The Metal back end (chunks 5.12-5.15): the same SPIR-V converted to MSL by
# SPIRV-Cross and built into fakk2.metallib (cmake/msl.cmake), placed beside
# the programs.
if(APPLE)
    find_program(FAKK2_SPIRV_CROSS spirv-cross REQUIRED)
    find_program(FAKK2_XCRUN xcrun REQUIRED)
    set(FAKK2_MSL_DIR "${CMAKE_BINARY_DIR}/msl")
    add_custom_command(
        OUTPUT "${FAKK2_MSL_DIR}/mtl_bindings.c" "${FAKK2_MSL_DIR}/fakk2.metallib"
        COMMAND "${CMAKE_COMMAND}" -DSPIRV_CROSS=${FAKK2_SPIRV_CROSS} -DXCRUN=${FAKK2_XCRUN}
                -DVARIANTS=${CMAKE_SOURCE_DIR}/engine/renderer_vk/shaders/variants.txt
                -DSPV=${FAKK2_SPIRV_DIR}/shaders/spirv -DOUT=${FAKK2_MSL_DIR}
                -P ${CMAKE_SOURCE_DIR}/cmake/msl.cmake
        DEPENDS "${FAKK2_SPIRV_DIR}/shaders/spirv/modules.stamp" engine/renderer_vk/shaders/variants.txt cmake/msl.cmake
        COMMENT "Converting the SPIR-V to Metal and building fakk2.metallib")
    add_custom_target(fakkmsl DEPENDS "${FAKK2_MSL_DIR}/fakk2.metallib")
    add_dependencies(fakkmsl fakkspirv)
    target_sources(fakkrenderer PRIVATE engine/renderer_mtl/mtl.m "${FAKK2_MSL_DIR}/mtl_bindings.c")
    set_source_files_properties(engine/renderer_mtl/mtl.m PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_include_directories(fakkrenderer PRIVATE engine/renderer_mtl)
    target_compile_definitions(fakkrenderer PRIVATE FAKK2_METAL)
    target_link_libraries(fakkrenderer PUBLIC "-framework Metal" "-framework QuartzCore" "-framework Foundation")
    add_dependencies(fakkrenderer fakkmsl)
endif()

# The engine side of the interface (engine/client) and the program.
add_executable(fakkview tools/fakkview/fakkview.c engine/client/cl_renderer.c tools/sdlsmoke/client_seam.c)
target_include_directories(fakkview PRIVATE engine/client)
target_link_libraries(fakkview PRIVATE fakkrenderer)
fakk2_link_engine(fakkview fakksdl)
fakk2_engine_warnings(fakkview)
if(APPLE)
    # the Metal shaders beside the program, wherever the generator puts it
    add_custom_command(TARGET fakkview POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FAKK2_MSL_DIR}/fakk2.metallib" "$<TARGET_FILE_DIR:fakkview>/fakk2.metallib"
        COMMENT "Copying fakk2.metallib beside fakkview")
endif()
