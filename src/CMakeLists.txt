include(E2CWhisper)
e2c_configure_whisper()

set(E2C_BUNDLE_RESOURCES
    resources/icons/app_icon.png
)

set(E2C_LIBRARY_SOURCES
    infrastructure/platform/DockerPlatformRuntime.cpp
    application/fleet/FleetService.cpp
    application/swarm/SwarmController.cpp
    application/vehicle/TelemetryNavigation.cpp
    application/vehicle/VehicleCommandSupport.cpp
    application/voice/VoiceCommandController.cpp
    application/voice/TranscriptCorrection.cpp
    application/voice/VoiceCommandDispatcher.cpp
    application/voice/VoiceSettings.cpp
    application/voice/VoiceToolCatalog.cpp
    application/voice/VoiceToolRegistry.cpp
    domain/assets/AssetTypes.cpp
    domain/navigation/GeoMath.cpp
    domain/swarm/Boids.cpp
    infrastructure/vehicle/QGrpcVehicleCommandApi.cpp
    infrastructure/vehicle/VehicleProtoConverters.cpp
    infrastructure/voice/AudioConditioning.cpp
    infrastructure/voice/MicrophoneCapture.cpp
    infrastructure/voice/OllamaChatClient.cpp
    infrastructure/voice/OllamaMessageCodec.cpp
    infrastructure/voice/TranscriptFilters.cpp
    infrastructure/vehicle/RawTelemetryDecoder.cpp
    infrastructure/vehicle/TelemetryUtils.cpp
    infrastructure/vehicle/VehicleCommandRequests.cpp
    ui/dialogs/AddAssetDialog.cpp
    ui/dialogs/CreateSwarmDialog.cpp
    ui/dialogs/VoiceSettingsDialog.cpp
    ui/helpers/WidgetStyling.cpp
    ui/main_window/InitialWindowGeometry.cpp
    ui/main_window/MainWindow.cpp
    ui/icons/AppIcon.cpp
    ui/models/FleetListModel.cpp
    ui/models/VehicleControlProfile.cpp
    ui/panels/AssetRosterPanel.cpp
    ui/panels/ControlPanel.cpp
    ui/panels/MapWorkspacePanel.cpp
    ui/panels/MissionSidebar.cpp
    ui/panels/RightSidebar.cpp
    ui/panels/SwarmPanel.cpp
    ui/panels/TelemetryPanel.cpp
    ui/panels/VideoWorkspacePanel.cpp
    ui/panels/VoiceAssistantPanel.cpp
    ui/shell/StatusStripWidget.cpp
    ui/shell/TopBarWidget.cpp
    ui/theme/Theme.cpp
    ui/theme/ThemeTokens.cpp
    ui/voice/VoicePttFilter.cpp
    ui/widgets/ActionButtonGroup.cpp
    ui/widgets/AssetCardDelegate.cpp
    ui/widgets/AttitudeIndicator.cpp
    ui/widgets/MapWidget.cpp
    ui/widgets/VideoFeedSurface.cpp
)

set(E2C_LIBRARY_HEADERS
    application/fleet/AssetLink.h
    application/fleet/FleetService.h
    application/platform/PlatformRuntimeApi.h
    application/swarm/SwarmController.h
    application/vehicle/VehicleCommandApi.h
    application/vehicle/TelemetryNavigation.h
    application/vehicle/VehicleCommandSupport.h
    application/voice/AssetDirectory.h
    application/voice/LlmToolClient.h
    application/voice/SpeechTranscriber.h
    application/voice/TranscriptCorrection.h
    application/voice/VoiceCommandController.h
    application/voice/VoiceCommandDispatcher.h
    application/voice/VoiceSettings.h
    application/voice/VoiceToolCatalog.h
    application/voice/VoiceToolRegistry.h
    application/voice/VoiceToolTypes.h
    domain/assets/AssetTypes.h
    domain/mission/MissionItem.h
    domain/navigation/GeoPoint.h
    domain/navigation/GeoMath.h
    domain/swarm/Boids.h
    infrastructure/vehicle/QGrpcVehicleCommandApi.h
    infrastructure/vehicle/VehicleProtoConverters.h
    infrastructure/platform/DockerPlatformRuntime.h
    infrastructure/vehicle/RawTelemetryDecoder.h
    infrastructure/vehicle/TelemetryUtils.h
    infrastructure/vehicle/VehicleCommandRequests.h
    infrastructure/voice/AudioConditioning.h
    infrastructure/voice/MicrophoneCapture.h
    infrastructure/voice/OllamaChatClient.h
    infrastructure/voice/OllamaMessageCodec.h
    infrastructure/voice/TranscriptFilters.h
    ui/dialogs/AddAssetDialog.h
    ui/dialogs/CreateSwarmDialog.h
    ui/dialogs/VoiceSettingsDialog.h
    ui/helpers/AssetDisplay.h
    ui/helpers/GotoTargetSelection.h
    ui/helpers/WidgetStyling.h
    ui/icons/AppIcon.h
    ui/main_window/InitialWindowGeometry.h
    ui/main_window/MainWindow.h
    ui/models/AssetLink.h
    ui/models/FleetListModel.h
    ui/models/VehicleControlProfile.h
    ui/panels/AssetRosterPanel.h
    ui/panels/ControlPanel.h
    ui/panels/MapWorkspacePanel.h
    ui/panels/MissionSidebar.h
    ui/panels/RightSidebar.h
    ui/panels/SwarmPanel.h
    ui/panels/TelemetryPanel.h
    ui/panels/VideoWorkspacePanel.h
    ui/panels/VoiceAssistantPanel.h
    ui/shell/StatusStripWidget.h
    ui/shell/TopBarWidget.h
    ui/theme/Theme.h
    ui/theme/ThemeTokens.h
    ui/theme/UiTokens.h
    ui/voice/MainWindowAssetDirectory.h
    ui/voice/VoicePttFilter.h
    ui/widgets/ActionButtonGroup.h
    ui/widgets/AssetCardDelegate.h
    ui/widgets/AttitudeIndicator.h
    ui/widgets/MapLoadRetryPolicy.h
    ui/widgets/MapWidget.h
    ui/widgets/VideoFeedSurface.h
)

if(E2C_WHISPER_FOUND)
    list(APPEND E2C_LIBRARY_SOURCES infrastructure/voice/WhisperTranscriber.cpp)
    list(APPEND E2C_LIBRARY_HEADERS infrastructure/voice/WhisperTranscriber.h)
endif()

# Ground sensor workspace (top-bar "Sensor View" tab). Configure with -DE2C_ENABLE_SENSOR_VIEW=OFF
# to drop the tab and its sources without touching any code.
option(E2C_ENABLE_SENSOR_VIEW "Build the ground sensor workspace tab" ON)
if(E2C_ENABLE_SENSOR_VIEW)
    list(APPEND E2C_LIBRARY_SOURCES ui/panels/SensorWorkspacePanel.cpp)
    list(APPEND E2C_LIBRARY_HEADERS ui/panels/SensorWorkspacePanel.h)
endif()

# 3D map (CesiumJS) behind a 2D | 3D switch on the Fly View map. Configure with
# -DE2C_ENABLE_MAP_3D=OFF to drop it without touching any code.
option(E2C_ENABLE_MAP_3D "Build the 3D map view" ON)
set(E2C_APP_RESOURCE_FILES
    # Inter (SIL Open Font License, see resources/fonts/Inter-LICENSE.txt): the Dark/Day UI font.
    resources/fonts/Inter-Regular.ttf
    resources/fonts/Inter-Medium.ttf
    resources/fonts/Inter-SemiBold.ttf
    resources/fonts/Inter-Bold.ttf
    resources/icons/app_icon.jpg
    resources/map/map.html
    resources/theme/structure.qss
)
if(E2C_ENABLE_MAP_3D)
    list(APPEND E2C_LIBRARY_SOURCES ui/widgets/Map3DWidget.cpp)
    list(APPEND E2C_LIBRARY_HEADERS ui/widgets/Map3DWidget.h)
    list(APPEND E2C_APP_RESOURCE_FILES resources/map/map3d.html)
endif()

set_source_files_properties(${E2C_BUNDLE_RESOURCES} PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources"
)

set(E2C_PROTO_SUBMODULE_DIR "${PROJECT_SOURCE_DIR}/proto")
set(E2C_PROTO_BASE_DIR "${E2C_PROTO_SUBMODULE_DIR}/proto")
set(E2C_UAV_TYPES_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/uav/common/types.proto")
set(E2C_UAV_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/uav/common/command.proto")
set(E2C_USV_TYPES_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/usv/common/types.proto")
set(E2C_USV_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/usv/common/command.proto")

if(NOT EXISTS "${E2C_UAV_PROTO_FILE}" OR NOT EXISTS "${E2C_UAV_TYPES_PROTO_FILE}" OR
   NOT EXISTS "${E2C_USV_PROTO_FILE}" OR NOT EXISTS "${E2C_USV_TYPES_PROTO_FILE}")
    message(FATAL_ERROR
        "Expected UAV and USV proto files under ${E2C_PROTO_BASE_DIR}. "
        "Run `git submodule update --init --recursive` to fetch the proto submodule.")
endif()

set(E2C_QT_PROTO_STAGING_DIR "${CMAKE_CURRENT_BINARY_DIR}/qt_proto/uav")
set(E2C_QT_TYPES_PROTO_FILE "${E2C_QT_PROTO_STAGING_DIR}/types.proto")
set(E2C_QT_COMMAND_PROTO_FILE "${E2C_QT_PROTO_STAGING_DIR}/command.proto")
set(E2C_NATIVE_PROTO_STAGING_DIR "${CMAKE_CURRENT_BINARY_DIR}/native_proto/uav")
set(E2C_NATIVE_TYPES_PROTO_FILE "${E2C_NATIVE_PROTO_STAGING_DIR}/types.proto")
set(E2C_NATIVE_COMMAND_PROTO_FILE "${E2C_NATIVE_PROTO_STAGING_DIR}/command.proto")
set(E2C_NATIVE_PROTO_ROOT_DIR "${CMAKE_CURRENT_BINARY_DIR}/native_proto")
set(E2C_NATIVE_USV_PROTO_STAGING_DIR "${E2C_NATIVE_PROTO_ROOT_DIR}/usv")
set(E2C_NATIVE_USV_TYPES_PROTO_FILE "${E2C_NATIVE_USV_PROTO_STAGING_DIR}/types.proto")
set(E2C_NATIVE_USV_COMMAND_PROTO_FILE "${E2C_NATIVE_USV_PROTO_STAGING_DIR}/command.proto")

file(MAKE_DIRECTORY "${E2C_QT_PROTO_STAGING_DIR}")
configure_file("${E2C_UAV_TYPES_PROTO_FILE}" "${E2C_QT_TYPES_PROTO_FILE}" COPYONLY)
file(READ "${E2C_UAV_PROTO_FILE}" E2C_UAV_COMMAND_PROTO_CONTENT)
string(REPLACE "import \"platforms/uav/common/types.proto\";"
               "import \"types.proto\";"
               E2C_QT_COMMAND_PROTO_CONTENT
               "${E2C_UAV_COMMAND_PROTO_CONTENT}")
if(E2C_QT_COMMAND_PROTO_CONTENT STREQUAL E2C_UAV_COMMAND_PROTO_CONTENT)
    message(FATAL_ERROR
        "Failed to rewrite the UAV command.proto import for Qt code generation.")
endif()
file(WRITE "${E2C_QT_COMMAND_PROTO_FILE}" "${E2C_QT_COMMAND_PROTO_CONTENT}")

file(MAKE_DIRECTORY "${E2C_NATIVE_PROTO_STAGING_DIR}")
file(READ "${E2C_UAV_TYPES_PROTO_FILE}" E2C_UAV_TYPES_PROTO_CONTENT)
string(REPLACE "package e2c.gcs.asset.uav.common;"
               "package e2c.nativegrpc.asset.uav.common;"
               E2C_NATIVE_TYPES_PROTO_CONTENT
               "${E2C_UAV_TYPES_PROTO_CONTENT}")
if(E2C_NATIVE_TYPES_PROTO_CONTENT STREQUAL E2C_UAV_TYPES_PROTO_CONTENT)
    message(FATAL_ERROR
        "Failed to rewrite the UAV types.proto package for native gRPC code generation.")
endif()
file(WRITE "${E2C_NATIVE_TYPES_PROTO_FILE}" "${E2C_NATIVE_TYPES_PROTO_CONTENT}")

string(REPLACE "package e2c.gcs.asset.uav.common;"
               "package e2c.nativegrpc.asset.uav.common;"
               E2C_NATIVE_COMMAND_PROTO_CONTENT
               "${E2C_UAV_COMMAND_PROTO_CONTENT}")
string(REPLACE "import \"platforms/uav/common/types.proto\";"
               "import \"types.proto\";"
               E2C_NATIVE_COMMAND_PROTO_CONTENT
               "${E2C_NATIVE_COMMAND_PROTO_CONTENT}")
if(E2C_NATIVE_COMMAND_PROTO_CONTENT STREQUAL E2C_UAV_COMMAND_PROTO_CONTENT)
    message(FATAL_ERROR
        "Failed to rewrite the UAV command.proto package/imports for native gRPC code generation.")
endif()
file(WRITE "${E2C_NATIVE_COMMAND_PROTO_FILE}" "${E2C_NATIVE_COMMAND_PROTO_CONTENT}")

file(MAKE_DIRECTORY "${E2C_NATIVE_USV_PROTO_STAGING_DIR}")
file(READ "${E2C_USV_TYPES_PROTO_FILE}" E2C_USV_TYPES_PROTO_CONTENT)
string(REPLACE "package e2c.gcs.asset.usv.common;"
               "package e2c.nativegrpc.asset.usv.common;"
               E2C_NATIVE_USV_TYPES_PROTO_CONTENT
               "${E2C_USV_TYPES_PROTO_CONTENT}")
if(E2C_NATIVE_USV_TYPES_PROTO_CONTENT STREQUAL E2C_USV_TYPES_PROTO_CONTENT)
    message(FATAL_ERROR
        "Failed to rewrite the USV types.proto package for native gRPC code generation.")
endif()
file(WRITE "${E2C_NATIVE_USV_TYPES_PROTO_FILE}" "${E2C_NATIVE_USV_TYPES_PROTO_CONTENT}")

file(READ "${E2C_USV_PROTO_FILE}" E2C_USV_COMMAND_PROTO_CONTENT)
string(REPLACE "package e2c.gcs.asset.usv.common;"
               "package e2c.nativegrpc.asset.usv.common;"
               E2C_NATIVE_USV_COMMAND_PROTO_CONTENT
               "${E2C_USV_COMMAND_PROTO_CONTENT}")
string(REPLACE "import \"platforms/usv/common/types.proto\";"
               "import \"usv/types.proto\";"
               E2C_NATIVE_USV_COMMAND_PROTO_CONTENT
               "${E2C_NATIVE_USV_COMMAND_PROTO_CONTENT}")
if(E2C_NATIVE_USV_COMMAND_PROTO_CONTENT STREQUAL E2C_USV_COMMAND_PROTO_CONTENT)
    message(FATAL_ERROR
        "Failed to rewrite the USV command.proto package/imports for native gRPC code generation.")
endif()
file(WRITE "${E2C_NATIVE_USV_COMMAND_PROTO_FILE}" "${E2C_NATIVE_USV_COMMAND_PROTO_CONTENT}")

set(E2C_NATIVE_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/e2c_native_drone_proto")
set(E2C_NATIVE_TYPES_PB_SRC "${E2C_NATIVE_GENERATED_DIR}/types.pb.cc")
set(E2C_NATIVE_TYPES_PB_HDR "${E2C_NATIVE_GENERATED_DIR}/types.pb.h")
set(E2C_NATIVE_COMMAND_PB_SRC "${E2C_NATIVE_GENERATED_DIR}/command.pb.cc")
set(E2C_NATIVE_COMMAND_PB_HDR "${E2C_NATIVE_GENERATED_DIR}/command.pb.h")
set(E2C_NATIVE_COMMAND_GRPC_SRC "${E2C_NATIVE_GENERATED_DIR}/command.grpc.pb.cc")
set(E2C_NATIVE_COMMAND_GRPC_HDR "${E2C_NATIVE_GENERATED_DIR}/command.grpc.pb.h")

add_custom_command(
    OUTPUT
        "${E2C_NATIVE_TYPES_PB_SRC}"
        "${E2C_NATIVE_TYPES_PB_HDR}"
        "${E2C_NATIVE_COMMAND_PB_SRC}"
        "${E2C_NATIVE_COMMAND_PB_HDR}"
        "${E2C_NATIVE_COMMAND_GRPC_SRC}"
        "${E2C_NATIVE_COMMAND_GRPC_HDR}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${E2C_NATIVE_GENERATED_DIR}"
    COMMAND $<TARGET_FILE:protobuf::protoc>
    ARGS
        "--proto_path=${E2C_NATIVE_PROTO_STAGING_DIR}"
        "--cpp_out=${E2C_NATIVE_GENERATED_DIR}"
        "--grpc_out=${E2C_NATIVE_GENERATED_DIR}"
        "--plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>"
        "${E2C_NATIVE_TYPES_PROTO_FILE}"
        "${E2C_NATIVE_COMMAND_PROTO_FILE}"
    DEPENDS
        "${E2C_NATIVE_TYPES_PROTO_FILE}"
        "${E2C_NATIVE_COMMAND_PROTO_FILE}"
        protobuf::protoc
        gRPC::grpc_cpp_plugin
    VERBATIM
)

add_library(e2c_native_drone_proto STATIC
    "${E2C_NATIVE_TYPES_PB_SRC}"
    "${E2C_NATIVE_COMMAND_PB_SRC}"
    "${E2C_NATIVE_COMMAND_GRPC_SRC}"
)

target_sources(e2c_native_drone_proto
    PRIVATE
        "${E2C_NATIVE_TYPES_PB_HDR}"
        "${E2C_NATIVE_COMMAND_PB_HDR}"
        "${E2C_NATIVE_COMMAND_GRPC_HDR}"
)

target_include_directories(e2c_native_drone_proto
    PUBLIC
        "${E2C_NATIVE_GENERATED_DIR}"
)

target_link_libraries(e2c_native_drone_proto
    PUBLIC
        gRPC::grpc++
        protobuf::libprotobuf
)

set(E2C_NATIVE_USV_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/e2c_native_asset_proto")
set(E2C_NATIVE_USV_TYPES_PB_SRC "${E2C_NATIVE_USV_GENERATED_DIR}/usv/types.pb.cc")
set(E2C_NATIVE_USV_TYPES_PB_HDR "${E2C_NATIVE_USV_GENERATED_DIR}/usv/types.pb.h")
set(E2C_NATIVE_USV_COMMAND_PB_SRC "${E2C_NATIVE_USV_GENERATED_DIR}/usv/command.pb.cc")
set(E2C_NATIVE_USV_COMMAND_PB_HDR "${E2C_NATIVE_USV_GENERATED_DIR}/usv/command.pb.h")
set(E2C_NATIVE_USV_COMMAND_GRPC_SRC "${E2C_NATIVE_USV_GENERATED_DIR}/usv/command.grpc.pb.cc")
set(E2C_NATIVE_USV_COMMAND_GRPC_HDR "${E2C_NATIVE_USV_GENERATED_DIR}/usv/command.grpc.pb.h")

add_custom_command(
    OUTPUT
        "${E2C_NATIVE_USV_TYPES_PB_SRC}"
        "${E2C_NATIVE_USV_TYPES_PB_HDR}"
        "${E2C_NATIVE_USV_COMMAND_PB_SRC}"
        "${E2C_NATIVE_USV_COMMAND_PB_HDR}"
        "${E2C_NATIVE_USV_COMMAND_GRPC_SRC}"
        "${E2C_NATIVE_USV_COMMAND_GRPC_HDR}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${E2C_NATIVE_USV_GENERATED_DIR}/usv"
    COMMAND $<TARGET_FILE:protobuf::protoc>
    ARGS
        "--proto_path=${E2C_NATIVE_PROTO_ROOT_DIR}"
        "--cpp_out=${E2C_NATIVE_USV_GENERATED_DIR}"
        "--grpc_out=${E2C_NATIVE_USV_GENERATED_DIR}"
        "--plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>"
        "${E2C_NATIVE_USV_TYPES_PROTO_FILE}"
        "${E2C_NATIVE_USV_COMMAND_PROTO_FILE}"
    DEPENDS
        "${E2C_NATIVE_USV_TYPES_PROTO_FILE}"
        "${E2C_NATIVE_USV_COMMAND_PROTO_FILE}"
        protobuf::protoc
        gRPC::grpc_cpp_plugin
    VERBATIM
)

add_library(e2c_native_usv_proto STATIC
    "${E2C_NATIVE_USV_TYPES_PB_SRC}"
    "${E2C_NATIVE_USV_COMMAND_PB_SRC}"
    "${E2C_NATIVE_USV_COMMAND_GRPC_SRC}"
)

target_sources(e2c_native_usv_proto
    PRIVATE
        "${E2C_NATIVE_USV_TYPES_PB_HDR}"
        "${E2C_NATIVE_USV_COMMAND_PB_HDR}"
        "${E2C_NATIVE_USV_COMMAND_GRPC_HDR}"
)

target_include_directories(e2c_native_usv_proto
    PUBLIC
        "${E2C_NATIVE_USV_GENERATED_DIR}"
)

target_link_libraries(e2c_native_usv_proto
    PUBLIC
        gRPC::grpc++
        protobuf::libprotobuf
)

add_library(e2c_drone_proto_types STATIC)

qt_add_protobuf(e2c_drone_proto_types
    PROTO_FILES
        ${E2C_QT_TYPES_PROTO_FILE}
    PROTO_FILES_BASE_DIR
        ${E2C_QT_PROTO_STAGING_DIR}
)

target_link_libraries(e2c_drone_proto_types
    PUBLIC
        Qt6::Protobuf
)

add_library(e2c_drone_proto STATIC)

qt_add_protobuf(e2c_drone_proto
    GENERATE_PACKAGE_SUBFOLDERS
    PROTO_FILES
        ${E2C_QT_COMMAND_PROTO_FILE}
    PROTO_FILES_BASE_DIR
        ${E2C_QT_PROTO_STAGING_DIR}
    PROTO_INCLUDES
        ${E2C_QT_PROTO_STAGING_DIR}
)

qt_add_grpc(e2c_drone_proto CLIENT
    GENERATE_PACKAGE_SUBFOLDERS
    PROTO_FILES
        ${E2C_QT_COMMAND_PROTO_FILE}
    PROTO_FILES_BASE_DIR
        ${E2C_QT_PROTO_STAGING_DIR}
    PROTO_INCLUDES
        ${E2C_QT_PROTO_STAGING_DIR}
)

target_link_libraries(e2c_drone_proto
    PUBLIC
        e2c_drone_proto_types
        Qt6::Grpc
        Qt6::Protobuf
)

add_library(e2c_ui STATIC
    ${E2C_LIBRARY_SOURCES}
    ${E2C_LIBRARY_HEADERS}
)

qt_add_resources(e2c_ui e2c_app_resources
    PREFIX "/"
    FILES ${E2C_APP_RESOURCE_FILES}
)

target_include_directories(e2c_ui
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_definitions(e2c_ui
    PRIVATE
        E2C_ORCHESTRATOR_SOURCE_DIR="${PROJECT_SOURCE_DIR}/orchestrator"
)

target_link_libraries(e2c_ui
    PUBLIC
        e2c_drone_proto
        e2c_native_drone_proto
        e2c_native_usv_proto
        Qt6::Multimedia
        Qt6::MultimediaWidgets
        Qt6::Network
        Qt6::Widgets
        Qt6::WebChannel
        Qt6::WebEngineWidgets
)

if(E2C_ENABLE_MAP_3D)
    target_compile_definitions(e2c_ui
        PUBLIC E2C_ENABLE_MAP_3D
        PRIVATE E2C_CESIUM_TOKEN_SOURCE_FILE="${PROJECT_SOURCE_DIR}/cesium-ion.token"
            E2C_CESIUM_BASE_URL="https://cdn.jsdelivr.net/npm/cesium@1.147.0/Build/Cesium/"
    )
endif()

if(E2C_ENABLE_SENSOR_VIEW)
    target_compile_definitions(e2c_ui
        PUBLIC E2C_ENABLE_SENSOR_VIEW
        PRIVATE E2C_SENSOR_FEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}/sensor-feeds"
    )
endif()

if(E2C_WHISPER_FOUND)
    target_link_libraries(e2c_ui PUBLIC whisper)
    target_compile_definitions(e2c_ui PUBLIC E2C_HAS_WHISPER)
endif()

qt_add_executable(${PROJECT_NAME}
    app/main.cpp
    ${E2C_BUNDLE_RESOURCES}
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        e2c_ui
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_ICON_FILE app_icon.png
    # Custom template adds NSMicrophoneUsageDescription; without it macOS kills the
    # process on the first microphone access.
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/cmake/MacOSXBundleInfo.plist.in
    WIN32_EXECUTABLE TRUE
    BUNDLE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
