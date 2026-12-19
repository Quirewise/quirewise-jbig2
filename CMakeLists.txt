cmake_minimum_required(VERSION 3.21)
project(QuirewiseJbig2 VERSION 0.9.0 LANGUAGES C)

# Quirewise JBIG2: a standalone ITU-T T.88 bilevel codec with no dependencies.
# Standalone format package so the format can evolve, be tested and be
# shipped on its own.

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

option(QUIREWISE_JBIG2_BUILD_SHARED "Build as a shared library" OFF)
option(QUIREWISE_JBIG2_BUILD_TOOL "Build the jbig2 command line tool" ON)

if(QUIREWISE_JBIG2_BUILD_SHARED)
    set(QW_LIBRARY_TYPE SHARED)
else()
    set(QW_LIBRARY_TYPE STATIC)
endif()

if(NOT TARGET Quirewise::Types)
    if(QUIREWISE_TYPES_SOURCE_DIR)
        add_subdirectory("${QUIREWISE_TYPES_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/quirewise-types")
    else()
        find_package(QuirewiseTypes CONFIG REQUIRED)
    endif()
endif()

add_library(quirewise_jbig2 ${QW_LIBRARY_TYPE}
    src/jbig2.c
    src/jbig2_mq.c
    src/jbig2_generic.c
    src/jbig2_stream.c
    src/jbig2_decode.c
    src/internal/mmr.c)
add_library(Quirewise::Jbig2 ALIAS quirewise_jbig2)
set_target_properties(quirewise_jbig2 PROPERTIES
    EXPORT_NAME Jbig2
    OUTPUT_NAME quirewise_jbig2
    POSITION_INDEPENDENT_CODE ON
    C_STANDARD 11
    C_STANDARD_REQUIRED ON)
target_link_libraries(quirewise_jbig2 PUBLIC Quirewise::Types)
target_compile_features(quirewise_jbig2 PUBLIC c_std_11)
target_include_directories(quirewise_jbig2
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(MSVC)
    target_compile_options(quirewise_jbig2 PRIVATE /W4)
else()
    target_compile_options(quirewise_jbig2 PRIVATE -Wall -Wextra -Wpedantic
        -Wshadow -Wstrict-prototypes -Wmissing-prototypes)
endif()

if(QUIREWISE_JBIG2_BUILD_TOOL)
    add_executable(jbig2 tools/jbig2tool.c)
    target_compile_features(jbig2 PRIVATE c_std_11)
    target_link_libraries(jbig2 PRIVATE Quirewise::Jbig2)
    if(MSVC)
        target_compile_options(jbig2 PRIVATE /W4)
    else()
        target_compile_options(jbig2 PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    install(TARGETS jbig2 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(TARGETS quirewise_jbig2 EXPORT QuirewiseJbig2Targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT QuirewiseJbig2Targets
    NAMESPACE Quirewise::
    FILE QuirewiseJbig2Targets.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QuirewiseJbig2)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/QuirewiseJbig2Config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/QuirewiseJbig2Config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QuirewiseJbig2)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/QuirewiseJbig2ConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/QuirewiseJbig2Config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/QuirewiseJbig2ConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QuirewiseJbig2)

if(BUILD_TESTING)
    function(qw_jbig2_test name source)
        add_executable(${name} ${source})
        target_compile_features(${name} PRIVATE c_std_11)
        target_include_directories(${name} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_link_libraries(${name} PRIVATE Quirewise::Jbig2)
        add_test(NAME ${name} COMMAND ${name})
        set_tests_properties(${name} PROPERTIES
            ENVIRONMENT "QW_JBIG2_DATA_DIR=${CMAKE_CURRENT_SOURCE_DIR}/tests/data/jbig2")
    endfunction()

    qw_jbig2_test(quirewise_jbig2_test tests/jbig2_test.c)
    qw_jbig2_test(quirewise_jbig2_fuzz_smoke tests/jbig2_fuzz_smoke.c)

    if(TARGET jbig2)
        find_package(Python3 COMPONENTS Interpreter QUIET)
        if(Python3_Interpreter_FOUND)
            add_test(NAME quirewise_jbig2_tool
                COMMAND "${Python3_EXECUTABLE}"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/jbig2_tool_test.py"
                        "$<TARGET_FILE:jbig2>"
                        "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/jbig2")
        else()
            message(STATUS "Python3 not found; quirewise_jbig2_tool is skipped")
        endif()
    endif()
endif()
