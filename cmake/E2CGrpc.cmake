include_guard(GLOBAL)

include(E2CDepsRoot)

macro(e2c_configure_grpc)
  # .deps/grpc, or .deps/grpc-debug for MSVC Debug builds (see cmake/E2CDepsRoot.cmake).
  e2c_resolve_deps_root(E2C_GRPC_ROOT grpc
                        "Repo-local gRPC installation prefix used by the build scripts.")

  if(EXISTS "${E2C_GRPC_ROOT_ABS}/lib/cmake/grpc/gRPCConfig.cmake")
    set(E2C_USING_LOCAL_GRPC ON)
    set(E2C_GRPC_ROOT "${E2C_GRPC_ROOT_ABS}" CACHE PATH
        "Repo-local gRPC installation prefix used by the build scripts." FORCE)
    message(STATUS "Using repo-local gRPC from ${E2C_GRPC_ROOT_ABS}")

    # The local toolchain is self-contained (static protobuf/abseil/re2/c-ares/BoringSSL), so
    # resolve every package of that stack from it alone. Searching the system here could mix
    # e.g. a Homebrew protobuf with the local gRPC. Drop package dirs cached from an earlier
    # configure that used the system packages, since find_package() reuses a cached <Pkg>_DIR.
    foreach(_e2c_pkg absl utf8_range Protobuf protobuf re2 c-ares gRPC)
      if(DEFINED ${_e2c_pkg}_DIR)
        string(FIND "${${_e2c_pkg}_DIR}" "${E2C_GRPC_ROOT_ABS}/" _e2c_pkg_pos)
        if(NOT _e2c_pkg_pos EQUAL 0)
          unset(${_e2c_pkg}_DIR CACHE)
          unset(${_e2c_pkg}_DIR)
        endif()
      endif()
    endforeach()
    set(_e2c_grpc_hint PATHS "${E2C_GRPC_ROOT_ABS}" NO_DEFAULT_PATH)
    find_package(absl REQUIRED CONFIG ${_e2c_grpc_hint})
    find_package(utf8_range QUIET CONFIG ${_e2c_grpc_hint})
    # Qt's FindWrapProtoc looks protobuf up as `protobuf` (cached in protobuf_DIR, distinct from
    # Protobuf_DIR); pin both spellings here or Qt loads a second, system protobuf on top.
    find_package(protobuf REQUIRED CONFIG NAMES protobuf Protobuf ${_e2c_grpc_hint})
    find_package(Protobuf REQUIRED CONFIG ${_e2c_grpc_hint})
    find_package(re2 QUIET CONFIG ${_e2c_grpc_hint})
    find_package(c-ares QUIET CONFIG ${_e2c_grpc_hint})
    list(PREPEND CMAKE_PREFIX_PATH "${E2C_GRPC_ROOT_ABS}")
    find_package(gRPC REQUIRED CONFIG ${_e2c_grpc_hint})
  elseif(MSVC)
    # There is no packaged gRPC to fall back on with MSVC, and a toolchain built for the other
    # C++ runtime can't be linked, so stop with the command that fixes it.
    if(E2C_GRPC_ROOT_ABS MATCHES "-debug$")
      set(_e2c_grpc_setup_args " -BuildType Debug")
    else()
      set(_e2c_grpc_setup_args "")
    endif()
    message(FATAL_ERROR
            "Repo-local gRPC was not found at ${E2C_GRPC_ROOT_ABS}. Build it with "
            "`.\\scripts\\setup-grpc.ps1${_e2c_grpc_setup_args}`, or use .\\scripts\\build.ps1, "
            "which does that automatically.")
  else()
    set(E2C_USING_LOCAL_GRPC OFF)
    message(WARNING
            "Repo-local gRPC was not found at ${E2C_GRPC_ROOT_ABS}; falling back to "
            "system-installed gRPC/protobuf packages. The resulting binary links those shared "
            "libraries and will stop launching when the system package manager upgrades them. "
            "Run ./scripts/setup-grpc.sh for a pinned, self-contained toolchain.")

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
