set(E2C_TEST_SOURCES
    unit/DomainModelTests.cpp
    unit/InitialWindowGeometryTests.cpp
    unit/BoidsTests.cpp
    unit/GeoMathTests.cpp
    unit/SwarmControllerTests.cpp
    unit/FleetServiceTests.cpp
    unit/FleetListModelTests.cpp
    unit/RawTelemetryDecoderTests.cpp
    unit/VehicleProtoConvertersTests.cpp
    unit/MicrophoneCaptureTests.cpp
    unit/AudioConditioningTests.cpp
    unit/TranscriptCorrectionTests.cpp
    unit/TranscriptFiltersTests.cpp
    unit/PlatformRuntimeTests.cpp
    unit/OllamaMessageCodecTests.cpp
    unit/MapLoadRetryPolicyTests.cpp
    unit/TelemetryUtilsTests.cpp
    unit/GotoTargetSelectionTests.cpp
    unit/TelemetryNavigationTests.cpp
    unit/GrpcEndpointTests.cpp
    unit/VehicleCommandRequestsTests.cpp
    unit/VoiceCommandDispatcherTests.cpp
    unit/VoiceControllerTests.cpp
    unit/VoiceToolRegistryTests.cpp
    unit/WhisperTranscriberSmokeTests.cpp
    ui/AssetCardDelegateTests.cpp
    ui/AttitudeIndicatorTests.cpp
    ui/MainWindowLayoutTests.cpp
    ui/ShellWidgetTests.cpp
    ui/TelemetryPanelTests.cpp
    ui/VideoFeedSurfaceTests.cpp
    ui/VideoWorkspacePanelTests.cpp
    ui/VoiceAssistantPanelTests.cpp
    ui/WidgetStylingTests.cpp
)

if(E2C_ENABLE_MAP_3D)
    list(APPEND E2C_TEST_SOURCES ui/Map3DWidgetTests.cpp)
endif()

if(E2C_ENABLE_SENSOR_VIEW)
    list(APPEND E2C_TEST_SOURCES ui/SensorWorkspacePanelTests.cpp)
endif()

foreach(test_source IN LISTS E2C_TEST_SOURCES)
  get_filename_component(test_name "${test_source}" NAME_WE)

  add_executable(${test_name} ${test_source})

  target_include_directories(${test_name} PRIVATE ${PROJECT_SOURCE_DIR}/src)

  target_link_libraries(${test_name} PRIVATE
            e2c_ui
            Qt6::Test
            Qt6::Widgets
  )

  add_test(
        NAME ${test_name}
        COMMAND ${test_name}
  )

  set_tests_properties(${test_name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )

  # Windows has no rpath: put the Qt kit's bin directory (its DLLs) on PATH so the tests also
  # run from a plain `ctest`, not only from scripts/build.ps1. ENVIRONMENT_MODIFICATION needs
  # CMake 3.22; with 3.21, run ctest with the Qt bin directory on PATH yourself.
  if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    set_tests_properties(${test_name} PROPERTIES
          ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
    )
  endif()
endforeach()
