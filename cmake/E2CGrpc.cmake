include_guard(GLOBAL)

macro(e2c_configure_grpc)
  if(NOT DEFINED E2C_GRPC_ROOT OR E2C_GRPC_ROOT STREQUAL "")
    set(E2C_GRPC_ROOT ".deps/grpc" CACHE PATH
        "Repo-local gRPC installation prefix used by the build scripts." FORCE)
  endif()

  get_filename_component(E2C_GRPC_ROOT_ABS "${E2C_GRPC_ROOT}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")

  if(EXISTS "${E2C_GRPC_ROOT_ABS}")
    list(PREPEND CMAKE_PREFIX_PATH "${E2C_GRPC_ROOT_ABS}")
    set(E2C_GRPC_ROOT "${E2C_GRPC_ROOT_ABS}" CACHE PATH
        "Repo-local gRPC installation prefix used by the build scripts." FORCE)
    message(STATUS "Using repo-local gRPC from ${E2C_GRPC_ROOT_ABS}")
  else()
    message(STATUS
            "Repo-local gRPC was not found at ${E2C_GRPC_ROOT_ABS}; "
            "falling back to system-installed gRPC/protobuf packages.")
  endif()

  find_package(Protobuf QUIET CONFIG)
  if(NOT Protobuf_FOUND)
    find_package(Protobuf REQUIRED MODULE)
  endif()

  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND AND NOT OPENSSL_ROOT_DIR)
    pkg_get_variable(E2C_OPENSSL_ROOT openssl prefix)
    if(E2C_OPENSSL_ROOT)
      set(OPENSSL_ROOT_DIR "${E2C_OPENSSL_ROOT}")
    endif()
  endif()

  find_package(OpenSSL REQUIRED COMPONENTS SSL Crypto)
  find_package(gRPC QUIET CONFIG)
  if(NOT gRPC_FOUND)
    find_package(gRPC REQUIRED MODULE)
  endif()
endmacro()

function(e2c_add_grpc_proto_library target_name proto_file)
  if(NOT E2C_ENABLE_GRPC)
    message(FATAL_ERROR "e2c_add_grpc_proto_library called while E2C_ENABLE_GRPC=OFF")
  endif()

  get_filename_component(proto_abs "${proto_file}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
  if(NOT EXISTS "${proto_abs}")
    message(FATAL_ERROR "Proto file not found: ${proto_abs}")
  endif()

  file(RELATIVE_PATH proto_relative "${PROJECT_SOURCE_DIR}/proto" "${proto_abs}")
  if(proto_relative MATCHES "^\\.\\." OR proto_relative MATCHES "/\\.\\./")
    message(FATAL_ERROR
            "Proto file ${proto_abs} must live under ${PROJECT_SOURCE_DIR}/proto "
            "so proto_relative (${proto_relative}), proto_relative_dir, "
            "generated_root, and generated_proto_dir remain inside the generated "
            "proto output tree.")
  endif()
  get_filename_component(proto_relative_dir "${proto_relative}" DIRECTORY)
  get_filename_component(proto_stem "${proto_abs}" NAME_WE)

  set(generated_root "${CMAKE_CURRENT_BINARY_DIR}/generated/${target_name}")
  set(generated_proto_dir "${generated_root}/${proto_relative_dir}")

  set(proto_src "${generated_proto_dir}/${proto_stem}.pb.cc")
  set(proto_hdr "${generated_proto_dir}/${proto_stem}.pb.h")
  set(grpc_src "${generated_proto_dir}/${proto_stem}.grpc.pb.cc")
  set(grpc_hdr "${generated_proto_dir}/${proto_stem}.grpc.pb.h")

  add_custom_command(
      OUTPUT
          "${proto_src}"
          "${proto_hdr}"
          "${grpc_src}"
          "${grpc_hdr}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_proto_dir}"
      COMMAND $<TARGET_FILE:protobuf::protoc>
      ARGS
          "--proto_path=${PROJECT_SOURCE_DIR}/proto"
          "--cpp_out=${generated_root}"
          "--grpc_out=${generated_root}"
          "--plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>"
          "${proto_abs}"
      DEPENDS
          "${proto_abs}"
          protobuf::protoc
          gRPC::grpc_cpp_plugin
      VERBATIM
  )

  add_library(${target_name} STATIC
      "${proto_src}"
      "${grpc_src}"
  )

  target_sources(${target_name}
      PRIVATE
          "${proto_hdr}"
          "${grpc_hdr}"
  )

  target_include_directories(${target_name}
      PUBLIC
          "${generated_root}"
          "${PROJECT_SOURCE_DIR}/proto"
  )

  target_link_libraries(${target_name}
      PUBLIC
          gRPC::grpc++
          protobuf::libprotobuf
  )
endfunction()
