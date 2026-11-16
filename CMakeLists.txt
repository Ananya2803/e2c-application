cmake_minimum_required(VERSION 3.21)

# C is enabled (no C sources) because whisper.cpp's installed ggml-config.cmake links the
# OpenMP::OpenMP_C target on Linux, and find_package(OpenMP) only defines it with C enabled.
project(e2c VERSION 0.1.0 LANGUAGES C CXX)

include(GNUInstallDirs)
include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Resolve gRPC/protobuf before Qt: Qt's protobuf tooling looks up protoc on its own, and it must
# land on the same (repo-local, when present) protobuf as the rest of the build.
include(E2CGrpc)
e2c_configure_grpc()

find_package(Qt6 REQUIRED COMPONENTS Widgets WebChannel WebEngineWidgets Test Protobuf Grpc
                                   Multimedia MultimediaWidgets Network)

qt_standard_project_setup()

add_subdirectory(src)

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS ${PROJECT_NAME}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
