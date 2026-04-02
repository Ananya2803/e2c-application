cmake_minimum_required(VERSION 3.21)

project(e2c VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(E2C_ENABLE_GRPC "Enable the local gRPC/protobuf toolchain and generated targets." ON)
set(E2C_GRPC_ROOT "${PROJECT_SOURCE_DIR}/.deps/grpc" CACHE PATH
    "Repo-local gRPC installation prefix used by the build scripts.")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

if(E2C_ENABLE_GRPC)
  include(E2CGrpc)
  e2c_configure_grpc()
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets WebChannel WebEngineWidgets Test)

qt_standard_project_setup()

add_subdirectory(src)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
