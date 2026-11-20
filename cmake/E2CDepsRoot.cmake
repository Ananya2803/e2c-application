include_guard(GLOBAL)

# e2c_resolve_deps_root(<cache-var> <dir-name> <docstring>)
#
# Resolves the install prefix of a repo-local dependency built by scripts/setup-<dep>.{sh,ps1}
# into the cache variable <cache-var>, and sets <cache-var>_ABS to its absolute path in the
# caller's scope.
#
# The default is .deps/<dir-name>. MSVC can't link libraries built for the release C++ runtime
# (/MD) into a Debug (/MDd) binary, so the Windows setup scripts install a second copy for Debug
# builds, and MSVC Debug configurations default to .deps/<dir-name>-debug instead.
#
# The default follows the build type when a build directory is reconfigured (Debug -> Release, or
# back), so the build never links the copy for the other runtime. A value the user set explicitly
# is left alone.
function(e2c_resolve_deps_root cache_var dir_name docstring)
  if(MSVC AND CMAKE_CONFIGURATION_TYPES)
    message(FATAL_ERROR
            "Multi-config generators (Visual Studio, Ninja Multi-Config) aren't supported with "
            "MSVC, because ${cache_var} must match a single C++ runtime. Use a single-config "
            "generator such as Ninja with CMAKE_BUILD_TYPE set, as scripts/build.ps1 does.")
  endif()

  string(TOUPPER "${CMAKE_BUILD_TYPE}" build_type)
  if(MSVC AND build_type STREQUAL "DEBUG")
    set(default_root ".deps/${dir_name}-debug")
  else()
    set(default_root ".deps/${dir_name}")
  endif()

  # _<cache-var>_AUTO remembers the absolute default picked on the previous configure. While the
  # cached value still equals it, the user hasn't overridden it, so it may follow the build type.
  set(auto_var "_${cache_var}_AUTO")
  set(use_default FALSE)
  if(NOT DEFINED ${cache_var} OR "${${cache_var}}" STREQUAL "")
    set(use_default TRUE)
  elseif(DEFINED ${auto_var})
    get_filename_component(current_abs "${${cache_var}}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
    if(current_abs STREQUAL "${${auto_var}}")
      set(use_default TRUE)
    endif()
  endif()

  if(use_default)
    set(${cache_var} "${default_root}" CACHE PATH "${docstring}" FORCE)
  endif()

  get_filename_component(root_abs "${${cache_var}}" ABSOLUTE BASE_DIR "${PROJECT_SOURCE_DIR}")
  if(use_default)
    set(${auto_var} "${root_abs}" CACHE INTERNAL "Default ${cache_var} derived from the build type")
  else()
    unset(${auto_var} CACHE)
  endif()
  set(${cache_var}_ABS "${root_abs}" PARENT_SCOPE)
endfunction()
