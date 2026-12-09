# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - macOS targets built with the Xcode generator (chunk 2.11):
# the app shell, the unit-test bundle and the UI-test bundle. They replace
# the XcodeGen project (project.yml) of phases 0 and 1.


# Settings every macOS target shares (phase 0 decisions: arm64 only,
# macOS 14, ad-hoc signing, hardened runtime for products).
function(fakk2_xcode_defaults target)
    set_target_properties(${target} PROPERTIES
        XCODE_ATTRIBUTE_ARCHS "arm64"
        XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "YES"
        XCODE_ATTRIBUTE_MACOSX_DEPLOYMENT_TARGET "14.0"
        XCODE_ATTRIBUTE_CODE_SIGN_STYLE "Manual"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-"
        XCODE_ATTRIBUTE_DEVELOPMENT_TEAM ""
        XCODE_ATTRIBUTE_MARKETING_VERSION "${PROJECT_VERSION}"
        XCODE_ATTRIBUTE_CURRENT_PROJECT_VERSION "1"
        XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "YES"
        XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS "YES")
endfunction()

foreach(target fakkformats fakkminimp3 fakkengine fakknullinput fakkded fakkassets fakkzlib)
    fakk2_xcode_defaults(${target})
    set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "NO")
endforeach()
foreach(target fakkded fakkassets)
    set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME "YES")
endforeach()
# the sound system: snd_phase.m is Objective-C under ARC
fakk2_xcode_defaults(fakksound)
if(TARGET fgame)
    foreach(target fgame cgame fgameobj cgameobj)
        fakk2_xcode_defaults(${target})
        set_target_properties(${target} PROPERTIES XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "NO"
            XCODE_ATTRIBUTE_EXECUTABLE_PREFIX "" XCODE_ATTRIBUTE_EXECUTABLE_EXTENSION "dylib")
    endforeach()
endif()
set_target_properties(fakkded PROPERTIES
    XCODE_SCHEME_ARGUMENTS "+set dedicated 1 +exec default.cfg"
    # loads fgame.dylib, which has its own ad-hoc identity (phase 4)
    XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_SOURCE_DIR}/app/macos/fakkded.entitlements")

# Licence texts of the third-party code the game uses that asks for one in
# the bundle (audit A7.4): OpenAL Soft (LGPL, loaded at run time) and
# minimp3 (CC0, the MP3 decoder). Phase 9 adds the rest with the libraries.
set(FAKK2_LICENSES_DIR "${CMAKE_BINARY_DIR}/licenses")
configure_file(vendor/openal-soft/COPYING "${FAKK2_LICENSES_DIR}/OpenAL-Soft-COPYING.txt" COPYONLY)
configure_file(vendor/minimp3/LICENSE "${FAKK2_LICENSES_DIR}/minimp3-LICENSE.txt" COPYONLY)
set(FAKK2_LICENSE_FILES "${FAKK2_LICENSES_DIR}/OpenAL-Soft-COPYING.txt" "${FAKK2_LICENSES_DIR}/minimp3-LICENSE.txt")
set_source_files_properties(${FAKK2_LICENSE_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/Licenses)

# The app shell (phase 0): picks and remembers the retail data folder.
add_executable(Open-F.A.K.K.2 MACOSX_BUNDLE app/macos/main.mm app/macos/AppDelegate.mm app/macos/AppDelegate.h
    app/icon/AppIcon.icns ${FAKK2_LICENSE_FILES})
set_source_files_properties(app/icon/AppIcon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
target_link_libraries(Open-F.A.K.K.2 PRIVATE fakkformats "-framework Cocoa")
fakk2_strict_warnings(Open-F.A.K.K.2)
fakk2_xcode_defaults(Open-F.A.K.K.2)
set_target_properties(Open-F.A.K.K.2 PROPERTIES
    OUTPUT_NAME "Open-F.A.K.K.2"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/app/macos/Info.plist"
    XCODE_ATTRIBUTE_INFOPLIST_FILE "${CMAKE_SOURCE_DIR}/app/macos/Info.plist"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.openfakk2.Open-FAKK2"
    XCODE_ATTRIBUTE_PRODUCT_NAME "Open-F.A.K.K.2"
    XCODE_ATTRIBUTE_PRODUCT_MODULE_NAME "OpenFAKK2"
    XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME "YES"
    XCODE_ATTRIBUTE_COMBINE_HIDPI_IMAGES "YES"
    XCODE_ATTRIBUTE_DEVELOPMENT_LANGUAGE "en")

find_package(XCTest REQUIRED)

# Unit tests: the portable C++ suites under XCTest (tests/unit/XCTestAdapter.mm).
file(GLOB FAKK2_XCTEST_SOURCES CONFIGURE_DEPENDS tests/unit/*.cpp tests/unit/*.mm tests/unit/*.h)
list(FILTER FAKK2_XCTEST_SOURCES EXCLUDE REGEX "runner_main\\.cpp$")
# the option-menu patch is plain C++ (AnimationTests), as in fakktests
list(APPEND FAKK2_XCTEST_SOURCES engine/client/cl_uimenupatch.cpp)
add_library(OpenFAKK2Tests MODULE ${FAKK2_XCTEST_SOURCES})
set_target_properties(OpenFAKK2Tests PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION xctest
    XCTEST TRUE
    XCTEST_TESTEE Open-F.A.K.K.2
    XCODE_PRODUCT_TYPE com.apple.product-type.bundle.unit-test
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.openfakk2.OpenFAKK2Tests"
    XCODE_ATTRIBUTE_PRODUCT_NAME "OpenFAKK2Tests"
    XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE "YES"
    XCODE_ATTRIBUTE_INFOPLIST_KEY_NSPrincipalClass "FakkTestPrincipal"
    XCODE_ATTRIBUTE_CLANG_CXX_LANGUAGE_STANDARD "c++20")
target_compile_features(OpenFAKK2Tests PRIVATE cxx_std_20)
target_include_directories(OpenFAKK2Tests SYSTEM PRIVATE "${XCTest_INCLUDE_DIRS}")
target_compile_definitions(OpenFAKK2Tests PRIVATE "FAKK2_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\"")
target_link_libraries(OpenFAKK2Tests PRIVATE fakkformats fakksound fakknullinput fakkengine "${XCTest_FRAMEWORK}" "-framework Cocoa")
add_dependencies(OpenFAKK2Tests fakkded)
if(TARGET fgame)
    add_dependencies(OpenFAKK2Tests fgame)   # fakkded loads it from beside itself (suite T4)
endif()
fakk2_test_warnings(OpenFAKK2Tests)
fakk2_xcode_defaults(OpenFAKK2Tests)
# The Vulkan probe (T0.11) compiles against the Vulkan headers and opens the loader at run time.
find_path(FAKK2_VULKAN_INCLUDE vulkan/vulkan.h PATHS /opt/homebrew/opt/vulkan-headers/include /usr/local/include)
if(FAKK2_VULKAN_INCLUDE)
    target_include_directories(OpenFAKK2Tests SYSTEM PRIVATE "${FAKK2_VULKAN_INCLUDE}")
else()
    list(FILTER FAKK2_XCTEST_SOURCES EXCLUDE REGEX "VulkanProbeTests\\.cpp$")
    set_source_files_properties(tests/unit/VulkanProbeTests.cpp PROPERTIES HEADER_FILE_ONLY TRUE)
    message(STATUS "Vulkan headers not found: the Vulkan probe (T0.11) is left out")
endif()

# Suite T5 (RendererTests.cpp) runs fakkview from beside the bundle.
if(TARGET fakkview)
    add_dependencies(OpenFAKK2Tests fakkview)
endif()

# UI tests of the app shell (T0.8).
add_library(OpenFAKK2UITests MODULE tests/ui/AppShellUITests.m)
set_target_properties(OpenFAKK2UITests PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION xctest
    XCTEST TRUE
    XCTEST_TESTEE Open-F.A.K.K.2
    XCODE_PRODUCT_TYPE com.apple.product-type.bundle.ui-testing
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "org.openfakk2.OpenFAKK2UITests"
    XCODE_ATTRIBUTE_PRODUCT_NAME "OpenFAKK2UITests"
    XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE "YES"
    XCODE_ATTRIBUTE_TEST_TARGET_NAME "Open-F.A.K.K.2")
target_link_libraries(OpenFAKK2UITests PRIVATE "${XCTest_FRAMEWORK}" "-framework Cocoa")
target_include_directories(OpenFAKK2UITests SYSTEM PRIVATE "${XCTest_INCLUDE_DIRS}")
add_dependencies(OpenFAKK2UITests Open-F.A.K.K.2)
fakk2_strict_warnings(OpenFAKK2UITests)
fakk2_xcode_defaults(OpenFAKK2UITests)
