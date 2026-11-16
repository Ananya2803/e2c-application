include_guard(GLOBAL)

# Locates whisper.cpp for the voice command module. Unlike gRPC this dependency is optional:
# when it is absent the app still builds, with speech-to-text disabled (typed voice commands
# keep working). Set E2C_WHISPER_FOUND accordingly for the callers.
macro(e2c_configure_whisper)
  if(NOT DEFINED E2C_WHISPER_ROOT OR E2C_WHISPER_ROOT STREQUAL "")
    set(E2C_WHISPER_ROOT ".deps/whisper" CACHE PATH
        "Repo-local whisper.cpp installation prefix used by the build scripts." FORCE)
  endif()

  get_filename_component(E2C_WHISPER_ROOT_ABS "${E2C_WHISPER_ROOT}" ABSOLUTE
                         BASE_DIR "${PROJECT_SOURCE_DIR}")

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
    message(STATUS
            "whisper.cpp was not found; building without speech-to-text. "
            "Run ./scripts/setup-whisper.sh to enable voice transcription.")
  endif()
endmacro()
