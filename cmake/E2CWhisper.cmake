include_guard(GLOBAL)

include(E2CDepsRoot)

# Locates whisper.cpp for the voice command module. Unlike gRPC this dependency is optional:
# when it is absent the app still builds, with speech-to-text disabled (typed voice commands
# keep working). Set E2C_WHISPER_FOUND accordingly for the callers.
macro(e2c_configure_whisper)
  # .deps/whisper, or .deps/whisper-debug for MSVC Debug builds (see cmake/E2CDepsRoot.cmake).
  e2c_resolve_deps_root(E2C_WHISPER_ROOT whisper
                        "Repo-local whisper.cpp installation prefix used by the build scripts.")

  # find_package() reuses a cached <Pkg>_DIR, and whisper's and ggml's package configs cache each
  # library they locate with find_library() (whisper_LIBRARY, GGML_LIBRARY, GGML_BASE_LIBRARY and
  # one GGML_<BACKEND>_LIBRARY per backend). Drop entries left by an earlier configure against
  # another prefix (e.g. the debug-runtime copy before a switch to Release on MSVC), or the build
  # would keep linking the old libraries.
  get_cmake_property(_e2c_cache_vars CACHE_VARIABLES)
  foreach(_e2c_var IN LISTS _e2c_cache_vars)
    if(_e2c_var MATCHES "^(whisper_DIR|ggml_DIR|whisper_LIBRARY|GGML_([A-Z0-9_]+_)?LIBRARY)$")
      string(FIND "${${_e2c_var}}" "${E2C_WHISPER_ROOT_ABS}/" _e2c_var_pos)
      if(NOT _e2c_var_pos EQUAL 0)
        unset(${_e2c_var} CACHE)
        unset(${_e2c_var})
      endif()
    endif()
  endforeach()

  if(EXISTS "${E2C_WHISPER_ROOT_ABS}")
    list(PREPEND CMAKE_PREFIX_PATH "${E2C_WHISPER_ROOT_ABS}")
    set(E2C_WHISPER_ROOT "${E2C_WHISPER_ROOT_ABS}" CACHE PATH
        "Repo-local whisper.cpp installation prefix used by the build scripts." FORCE)
    message(STATUS "Using repo-local whisper.cpp from ${E2C_WHISPER_ROOT_ABS}")
  endif()

  find_package(whisper QUIET CONFIG)
  if(whisper_FOUND)
    set(E2C_WHISPER_FOUND TRUE)
    # Static whisper-config.cmake omits its ggml dependency; the sibling ggml package
    # defines the imported targets (including backend frameworks), so graft it on.
    find_package(ggml QUIET CONFIG)
    if(ggml_FOUND AND TARGET whisper)
      foreach(ggml_target ggml::ggml ggml::all)
        if(TARGET ${ggml_target})
          set_property(TARGET whisper APPEND PROPERTY
                       INTERFACE_LINK_LIBRARIES ${ggml_target})
        endif()
      endforeach()
    endif()
    message(STATUS "whisper.cpp found; voice speech-to-text enabled")
  else()
    set(E2C_WHISPER_FOUND FALSE)
    if(MSVC)
      if(E2C_WHISPER_ROOT_ABS MATCHES "-debug$")
        set(_e2c_whisper_setup "`.\\scripts\\setup-whisper.ps1 -BuildType Debug`")
      else()
        set(_e2c_whisper_setup "`.\\scripts\\setup-whisper.ps1`")
      endif()
    else()
      set(_e2c_whisper_setup "./scripts/setup-whisper.sh")
    endif()
    message(STATUS
            "whisper.cpp was not found; building without speech-to-text. "
            "Run ${_e2c_whisper_setup} to enable voice transcription.")
  endif()
endmacro()
