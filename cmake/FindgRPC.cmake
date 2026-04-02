include_guard(GLOBAL)

include(FindPackageHandleStandardArgs)

find_package(PkgConfig QUIET)

if(PkgConfig_FOUND)
  pkg_check_modules(PC_GRPCPP QUIET IMPORTED_TARGET grpc++)
endif()

find_program(gRPC_CPP_PLUGIN_EXECUTABLE NAMES grpc_cpp_plugin)
find_path(gRPC_INCLUDE_DIR NAMES grpcpp/grpcpp.h)

set(gRPC_GRPCPP_PROVIDER "")

if(TARGET PkgConfig::PC_GRPCPP)
  set(gRPC_GRPCPP_PROVIDER "PkgConfig::PC_GRPCPP")

  if(NOT TARGET gRPC::grpc++)
    add_library(gRPC::grpc++ INTERFACE IMPORTED)
    target_link_libraries(gRPC::grpc++ INTERFACE PkgConfig::PC_GRPCPP)
  endif()
elseif(gRPC_INCLUDE_DIR)
  find_library(gRPC_GRPCPP_LIBRARY NAMES grpc++)
  find_library(gRPC_GRPC_LIBRARY NAMES grpc)
  find_library(gRPC_GPR_LIBRARY NAMES gpr)

  if(gRPC_GRPCPP_LIBRARY)
    set(gRPC_GRPCPP_PROVIDER "${gRPC_GRPCPP_LIBRARY}")

    if(NOT TARGET gRPC::grpc++)
      add_library(gRPC::grpc++ UNKNOWN IMPORTED)
      set_target_properties(gRPC::grpc++ PROPERTIES
          IMPORTED_LOCATION "${gRPC_GRPCPP_LIBRARY}"
          INTERFACE_INCLUDE_DIRECTORIES "${gRPC_INCLUDE_DIR}"
      )

      if(gRPC_GRPC_LIBRARY)
        set_property(TARGET gRPC::grpc++ APPEND PROPERTY
                     INTERFACE_LINK_LIBRARIES "${gRPC_GRPC_LIBRARY}")
      endif()

      if(gRPC_GPR_LIBRARY)
        set_property(TARGET gRPC::grpc++ APPEND PROPERTY
                     INTERFACE_LINK_LIBRARIES "${gRPC_GPR_LIBRARY}")
      endif()

      if(TARGET protobuf::libprotobuf)
        set_property(TARGET gRPC::grpc++ APPEND PROPERTY
                     INTERFACE_LINK_LIBRARIES protobuf::libprotobuf)
      endif()
    endif()
  endif()
endif()

if(gRPC_CPP_PLUGIN_EXECUTABLE AND NOT TARGET gRPC::grpc_cpp_plugin)
  add_executable(gRPC::grpc_cpp_plugin IMPORTED)
  set_target_properties(gRPC::grpc_cpp_plugin PROPERTIES
      IMPORTED_LOCATION "${gRPC_CPP_PLUGIN_EXECUTABLE}"
  )
endif()

find_package_handle_standard_args(gRPC
    REQUIRED_VARS
        gRPC_GRPCPP_PROVIDER
        gRPC_CPP_PLUGIN_EXECUTABLE
)
