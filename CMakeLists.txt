# Copyright (c) 2026 QuanuX
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.31)
project(HiveDBWriterControl VERSION 0.2.0 LANGUAGES C CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
if(MSVC)
    set(CMAKE_CXX_STANDARD 20)
else()
    set(CMAKE_CXX_STANDARD 26)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if(NOT UNIX)
    message(FATAL_ERROR "HiveDBWriterControl requires POSIX")
endif()
find_package(HiveDBWriterRuntime 0.2.0 EXACT CONFIG REQUIRED)

get_target_property(defs HiveDB::hivedb INTERFACE_COMPILE_DEFINITIONS)
set(reader_only OFF)
if("HIVEDB_READER_ONLY=1" IN_LIST defs)
    set(reader_only ON)
endif()
if(DEFINED HIVEDB_READER_ONLY AND ((HIVEDB_READER_ONLY AND NOT reader_only)
                                  OR (reader_only AND NOT HIVEDB_READER_ONLY)))
    message(FATAL_ERROR "Selected HiveDB core mode conflicts with HIVEDB_READER_ONLY")
endif()
if(reader_only)
    message(FATAL_ERROR "Full HiveDB writer required")
endif()

add_library(hivedb_writer_control STATIC src/writer_control.cpp)
set_target_properties(hivedb_writer_control PROPERTIES EXPORT_NAME writer_control POSITION_INDEPENDENT_CODE ON)
target_link_libraries(hivedb_writer_control PUBLIC HiveDB::writer_runtime)
install(TARGETS hivedb_writer_control EXPORT HiveDBWriterControlTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
add_library(HiveDB::writer_control ALIAS hivedb_writer_control)
install(FILES include/hivedb/writer_control.hpp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/hivedb")
target_include_directories(hivedb_writer_control PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}")
install(EXPORT ${PROJECT_NAME}Targets NAMESPACE HiveDB:: DESTINATION "${package_dir}")
configure_package_config_file(Config.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Config.cmake" INSTALL_DESTINATION "${package_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
    COMPATIBILITY ExactVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake" DESTINATION "${package_dir}")
install(FILES LICENSE NOTICE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME}")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/blake3/LICENSE_A2")
    install(DIRECTORY third_party/blake3 DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME}"
        FILES_MATCHING PATTERN "LICENSE*")
endif()
