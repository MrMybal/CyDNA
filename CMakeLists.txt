cmake_minimum_required(VERSION 3.24)
project(CyDNA VERSION 0.1.0 LANGUAGES CXX)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/cydna/core/Version.h" _cydna_version_line
     REGEX "^#define CYDNA_VERSION_STRING ")
string(REGEX REPLACE "^#define CYDNA_VERSION_STRING \"([^\"]*)\".*" "\\1" _cydna_header_version "${_cydna_version_line}")
if(NOT _cydna_header_version STREQUAL PROJECT_VERSION)
    message(FATAL_ERROR "CyDNA: Version.h says ${_cydna_header_version}, project() says ${PROJECT_VERSION}")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(CYDNA_DETERMINISTIC "Strict IEEE-754 floating point (/fp:strict, -ffp-contract=off)" ON)
option(CYDNA_ENABLE_CYKINE "Build optional CyDNA::KineBridge on CyKine 0.4+" OFF)
option(CYDNA_BUILD_TESTS "Build CyDNA contract and regression tests" OFF)
option(CYDNA_BUILD_TOOLS "Build cydna-pack, which checks and completes .cydnapack files" OFF)
option(CYDNA_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
set(CYDNA_REFERENCE_PACK_DIR "" CACHE PATH "Optional folder of real .cydnapack files: each one becomes a test")

set(CYDNA_SLANG_DIR "" CACHE PATH "Optional Slang SDK root (bin/slangc) used to validate shared headers and shaders")
set(_cydna_slang_hints)
foreach(_cyd_root IN ITEMS "${CYDNA_SLANG_DIR}" "$ENV{SLANG_DIR}" "$ENV{VULKAN_SDK}")
    if(_cyd_root)
        list(APPEND _cydna_slang_hints "${_cyd_root}/bin" "${_cyd_root}/Bin" "${_cyd_root}")
    endif()
endforeach()
find_program(CYDNA_SLANGC_EXECUTABLE NAMES slangc slangc.exe HINTS ${_cydna_slang_hints})

function(cydna_apply_compiler_flags target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /wd4324 /permissive- /utf-8 /Zc:__cplusplus)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(CYDNA_DETERMINISTIC)
            target_compile_options(${target_name} PRIVATE /fp:strict)
        endif()
        if(CYDNA_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
        if(CYDNA_DETERMINISTIC)
            target_compile_options(${target_name} PRIVATE -fno-fast-math -ffp-contract=off)
        endif()
        if(CYDNA_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE -Werror)
        endif()
    endif()
    set_target_properties(${target_name} PROPERTIES CXX_EXTENSIONS OFF)
endfunction()

function(cydna_copy_runtime_dlls target_name)
    if(WIN32)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E
                $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${target_name}>>,copy_if_different,true>
                $<TARGET_RUNTIME_DLLS:${target_name}> $<TARGET_FILE_DIR:${target_name}>
            COMMAND_EXPAND_LISTS)
    endif()
endfunction()

find_package(CySkalyr 0.12.0 CONFIG REQUIRED)
message(STATUS "CyDNA: CySkalyr ${CySkalyr_VERSION} (${CySkalyr_DIR})")

# ---------------------------------------------------------------------------
# CyDNA::Core — runtime + offline deformers + GLB/.cychar/crowd cook
# ---------------------------------------------------------------------------
add_library(CyDNACore STATIC
    src/model/CanonicalTopology.cpp
    src/model/DnaDocument.cpp
    src/model/FacialChannels.cpp
    src/model/ArchetypePack.cpp
    src/model/SkinWeights.cpp
    src/deform/MorphEvaluator.cpp
    src/deform/JointRegressor.cpp
    src/deform/SurfaceAttachment.cpp
    src/deform/RbfTransfer.cpp
    src/deform/TriangleBvh.cpp
    src/deform/Measurements.cpp
    src/deform/CharacterEvaluator.cpp
    src/io/FileIo.cpp
    src/io/DnaCodec.cpp
    src/io/CyCharBundle.cpp
    src/cook/CrowdGenerator.cpp
)
add_library(CyDNA::Core ALIAS CyDNACore)
set_target_properties(CyDNACore PROPERTIES
    EXPORT_NAME Core
    POSITION_INDEPENDENT_CODE ON
    DEBUG_POSTFIX "d"
)
target_compile_features(CyDNACore PUBLIC cxx_std_20)
target_include_directories(CyDNACore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(CyDNACore PUBLIC CySkalyr::CySkalyr)
cydna_apply_compiler_flags(CyDNACore)

set(CYDNA_EXPORT_TARGETS CyDNACore)

# ---------------------------------------------------------------------------
# CyDNA::KineBridge — optional bridge to CyKine 0.4+
# ---------------------------------------------------------------------------
if(CYDNA_ENABLE_CYKINE)
    find_package(CyKine 0.4.0 CONFIG REQUIRED)
    message(STATUS "CyDNA: CyKine ${CyKine_VERSION} (${CyKine_DIR})")
    add_library(CyDNAKineBridge STATIC
        src/bridge/CyKineBridge.cpp
    )
    add_library(CyDNA::KineBridge ALIAS CyDNAKineBridge)
    set_target_properties(CyDNAKineBridge PROPERTIES
        EXPORT_NAME KineBridge
        POSITION_INDEPENDENT_CODE ON
        DEBUG_POSTFIX "d"
    )
    target_compile_features(CyDNAKineBridge PUBLIC cxx_std_20)
    target_link_libraries(CyDNAKineBridge PUBLIC CyDNA::Core CyKine::Core)
    cydna_apply_compiler_flags(CyDNAKineBridge)
    list(APPEND CYDNA_EXPORT_TARGETS CyDNAKineBridge)
endif()

add_library(CyDNA INTERFACE)
add_library(CyDNA::CyDNA ALIAS CyDNA)
target_link_libraries(CyDNA INTERFACE CyDNACore)
if(CYDNA_ENABLE_CYKINE)
    target_link_libraries(CyDNA INTERFACE CyDNAKineBridge)
endif()
list(APPEND CYDNA_EXPORT_TARGETS CyDNA)

set(CYDNA_INSTALL_SHADERSDIR "${CMAKE_INSTALL_DATADIR}/CyDNA/shaders")

install(TARGETS ${CYDNA_EXPORT_TARGETS}
    EXPORT CyDNATargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/cydna"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cydna"
    DESTINATION "${CYDNA_INSTALL_SHADERSDIR}"
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/cydna/shared"
    DESTINATION "${CYDNA_INSTALL_SHADERSDIR}/cydna"
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CyDNAConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/CyDNAConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyDNA"
    PATH_VARS CYDNA_INSTALL_SHADERSDIR
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/CyDNAConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(EXPORT CyDNATargets
    FILE CyDNATargets.cmake
    NAMESPACE CyDNA::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyDNA"
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/CyDNAConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/CyDNAConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/CyDNA"
)

# ---------------------------------------------------------------------------
# Tools
# ---------------------------------------------------------------------------
if(CYDNA_BUILD_TOOLS)
    add_executable(CyDNAPackTool tools/cydna_pack.cpp)
    set_target_properties(CyDNAPackTool PROPERTIES OUTPUT_NAME cydna-pack)
    target_link_libraries(CyDNAPackTool PRIVATE CyDNA::Core)
    cydna_apply_compiler_flags(CyDNAPackTool)
    cydna_copy_runtime_dlls(CyDNAPackTool)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(CYDNA_BUILD_TESTS)
    enable_testing()

    function(cydna_add_test_program test_name source_file)
        add_executable(${test_name} ${source_file})
        target_link_libraries(${test_name} PRIVATE CyDNA::CyDNA)
        target_include_directories(${test_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
        cydna_apply_compiler_flags(${test_name})
        cydna_copy_runtime_dlls(${test_name})
    endfunction()

    function(cydna_add_test test_name source_file)
        cydna_add_test_program(${test_name} ${source_file})
        add_test(NAME ${test_name} COMMAND ${test_name})
    endfunction()

    cydna_add_test(cydna_test_codec tests/test_codec.cpp)
    cydna_add_test(cydna_test_files tests/test_files.cpp)
    cydna_add_test(cydna_test_morph_rig tests/test_morph_and_rig.cpp)
    cydna_add_test(cydna_test_eyes tests/test_eyes.cpp)
    cydna_add_test(cydna_test_normals tests/test_normals.cpp)
    cydna_add_test(cydna_test_morph_normals tests/test_morph_normals.cpp)
    cydna_add_test(cydna_test_rbf tests/test_rbf.cpp)
    cydna_add_test(cydna_test_garment_speed tests/test_garment_speed.cpp)
    cydna_add_test(cydna_test_validation tests/test_validation.cpp)
    cydna_add_test(cydna_test_measurements tests/test_measurements.cpp)
    cydna_add_test(cydna_test_wrong_pack tests/test_wrong_pack.cpp)
    cydna_add_test(cydna_test_cychar_export tests/test_cychar_export.cpp)
    cydna_add_test(cydna_test_export_text tests/test_export_text.cpp)
    cydna_add_test(cydna_test_glb_skeleton tests/test_glb_skeleton.cpp)
    cydna_add_test(cydna_test_skin_weights tests/test_skin_weights.cpp)

    if(CYDNA_ENABLE_CYKINE)
        cydna_add_test(cydna_test_kine_bridge tests/test_kine_bridge.cpp)
    endif()

    # Real characters: too heavy for this repository, read where they are.
    cydna_add_test_program(cydna_test_reference_pack tests/test_reference_pack.cpp)
    set(_cydna_reference_packs)
    if(CYDNA_REFERENCE_PACK_DIR)
        file(GLOB _cydna_reference_packs CONFIGURE_DEPENDS "${CYDNA_REFERENCE_PACK_DIR}/*.cydnapack")
    endif()
    if(NOT _cydna_reference_packs)
        add_test(NAME cydna_reference_none COMMAND cydna_test_reference_pack)
        set_tests_properties(cydna_reference_none PROPERTIES SKIP_RETURN_CODE 77)
    endif()
    foreach(_cydna_pack IN LISTS _cydna_reference_packs)
        get_filename_component(_cydna_pack_name "${_cydna_pack}" NAME_WE)
        add_test(NAME "cydna_reference_${_cydna_pack_name}" COMMAND cydna_test_reference_pack "${_cydna_pack}")
    endforeach()

    if(CYDNA_SLANGC_EXECUTABLE)
        message(STATUS "CyDNA: validating Slang shaders with ${CYDNA_SLANGC_EXECUTABLE}")
        add_test(NAME cydna_slang_morph_eval
            COMMAND "${CYDNA_SLANGC_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cydna/CyDnaMorphEval.slang"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/include"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cydna"
                -target spirv -profile spirv_1_5 -entry cydMorphEvalMain -stage compute
                -o "${CMAKE_CURRENT_BINARY_DIR}/CyDnaMorphEval.spv"
        )
        add_test(NAME cydna_slang_wrinkle_eval
            COMMAND "${CYDNA_SLANGC_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cydna/CyDnaWrinkleEval.slang"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/include"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/shaders/cydna"
                -target spirv -profile spirv_1_5 -entry cydWrinkleEvalMain -stage compute
                -o "${CMAKE_CURRENT_BINARY_DIR}/CyDnaWrinkleEval.spv"
        )
    endif()
endif()
