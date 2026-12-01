# SPDX-License-Identifier: GPL-2.0-or-later
# Open-F.A.K.K.2 - chunk 9.3: make openfakk2.app self-contained. Run as a
# script (cmake -P -DCONFIG=<file>) after the app's code is copied in; the
# CONFIG file (written by cmake/GameApp.cmake) sets
#
#   APP        the .app folder
#   LIBS       ;-list of dylibs to copy into Contents/Frameworks (real files)
#   MOLTENVK   the MoltenVK dylib among LIBS, or empty: when set, an ICD
#              manifest naming it goes in Contents/Resources/vulkan/icd.d,
#              where the Vulkan loader looks first inside an app bundle
#   LICENSES   ;-list of name=path pairs copied to Contents/Resources/Licenses
#   GIT_REVISION_HEADER  the build's git_revision.h (build number, commit)
#
# Each copied dylib gets an @rpath install name, so `otool -L` shows no
# Homebrew path (T9.5); then everything is signed ad hoc, inside out (T9.1).

include("${CONFIG}")
set(fw "${APP}/Contents/Frameworks")
file(MAKE_DIRECTORY "${fw}")

foreach(lib IN LISTS LIBS)
    if(NOT EXISTS "${lib}")
        message(FATAL_ERROR "BundleLibs: ${lib} is missing")
    endif()
    get_filename_component(real "${lib}" REALPATH)
    get_filename_component(name "${lib}" NAME)
    file(COPY_FILE "${real}" "${fw}/${name}")
    file(CHMOD "${fw}/${name}" PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ)
    execute_process(COMMAND install_name_tool -id "@rpath/${name}" "${fw}/${name}"
        RESULT_VARIABLE rc ERROR_VARIABLE err)
    if(rc)
        message(FATAL_ERROR "install_name_tool on ${name}: ${err}")
    endif()
endforeach()

if(MOLTENVK)
    get_filename_component(name "${MOLTENVK}" NAME)
    file(MAKE_DIRECTORY "${APP}/Contents/Resources/vulkan/icd.d")
    # library_path is relative to the manifest
    file(WRITE "${APP}/Contents/Resources/vulkan/icd.d/MoltenVK_icd.json"
"{
    \"file_format_version\": \"1.0.0\",
    \"ICD\": {
        \"library_path\": \"../../../Frameworks/${name}\",
        \"api_version\": \"1.4.0\",
        \"is_portability_driver\": true
    }
}
")
endif()

set(lic "${APP}/Contents/Resources/Licenses")
file(MAKE_DIRECTORY "${lic}")
foreach(pair IN LISTS LICENSES)
    string(REPLACE "=" ";" parts "${pair}")
    list(GET parts 0 name)
    list(GET parts 1 path)
    if(EXISTS "${path}")
        file(COPY_FILE "${path}" "${lic}/${name}")
    else()
        message(WARNING "BundleLibs: licence ${path} is missing")
    endif()
endforeach()

# The app's own code loses its debug map (object-file paths in the build
# folder, A9.3); the dSYMs beside the app keep the symbols (chunk 9.5).
file(GLOB own "${APP}/Contents/MacOS/*")
foreach(code IN LISTS own)
    execute_process(COMMAND strip -S "${code}" RESULT_VARIABLE rc ERROR_VARIABLE err)
    if(rc)
        message(FATAL_ERROR "strip ${code}: ${err}")
    endif()
endforeach()

# Audit A9.4: the About box shows the build number (CFBundleVersion) and,
# under it, the commit, both from the build's git_revision.h.
if(GIT_REVISION_HEADER AND EXISTS "${GIT_REVISION_HEADER}")
    file(READ "${GIT_REVISION_HEADER}" rev)
    if(rev MATCHES "GIT_REVISION_BUILD_NUMBER ([0-9]+)" )
        set(count "${CMAKE_MATCH_1}")
        string(REGEX MATCH "GIT_REVISION_HASH_ABBREVIATED \"([^\"]*)\"" _ "${rev}")
        set(short "${CMAKE_MATCH_1}")
        set(plist "${APP}/Contents/Info.plist")
        execute_process(COMMAND /usr/libexec/PlistBuddy -c "Set :CFBundleVersion ${count}" "${plist}")
        execute_process(COMMAND /usr/libexec/PlistBuddy -c "Print :NSHumanReadableCopyright" "${plist}"
            OUTPUT_VARIABLE notice OUTPUT_STRIP_TRAILING_WHITESPACE)
        execute_process(COMMAND /usr/libexec/PlistBuddy -c
            "Set :NSHumanReadableCopyright Build ${count}, commit ${short}. ${notice}" "${plist}")
    endif()
endif()

# Sign inside out: the nested code first, then the app (--deep is deprecated).
file(GLOB nested "${fw}/*.dylib" "${APP}/Contents/MacOS/*.dylib")
foreach(code IN LISTS nested)
    execute_process(COMMAND codesign --force --sign - "${code}" RESULT_VARIABLE rc ERROR_VARIABLE err)
    if(rc)
        message(FATAL_ERROR "codesign ${code}: ${err}")
    endif()
endforeach()
execute_process(COMMAND codesign --force --sign - "${APP}" RESULT_VARIABLE rc ERROR_VARIABLE err)
if(rc)
    message(FATAL_ERROR "codesign ${APP}: ${err}")
endif()
