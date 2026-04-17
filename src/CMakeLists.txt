set(E2C_BUNDLE_RESOURCES
    resources/icons/app_icon.png
)

set(E2C_LIBRARY_SOURCES
    domain/assets/AssetTypes.cpp
    infrastructure/vehicle/QGrpcVehicleCommandApi.cpp
    infrastructure/vehicle/RawTelemetryDecoder.cpp
    infrastructure/vehicle/TelemetryUtils.cpp
    ui/dialogs/AddAssetDialog.cpp
    ui/helpers/WidgetStyling.cpp
    ui/main_window/MainWindow.cpp
    ui/icons/AppIcon.cpp
    ui/models/VehicleControlProfile.cpp
    ui/panels/AssetRosterPanel.cpp
    ui/panels/ControlPanel.cpp
    ui/panels/MapWorkspacePanel.cpp
    ui/panels/MissionSidebar.cpp
    ui/panels/RightSidebar.cpp
    ui/panels/TelemetryPanel.cpp
    ui/panels/VideoWorkspacePanel.cpp
    ui/shell/StatusStripWidget.cpp
    ui/shell/TopBarWidget.cpp
    ui/widgets/ActionButtonGroup.cpp
    ui/widgets/MapWidget.cpp
)

set(E2C_LIBRARY_HEADERS
    application/vehicle/VehicleCommandApi.h
    domain/assets/AssetTypes.h
    domain/mission/MissionItem.h
    domain/navigation/GeoPoint.h
    infrastructure/vehicle/QGrpcVehicleCommandApi.h
    infrastructure/vehicle/RawTelemetryDecoder.h
    infrastructure/vehicle/TelemetryUtils.h
    ui/dialogs/AddAssetDialog.h
    ui/helpers/AssetDisplay.h
    ui/helpers/WidgetStyling.h
    ui/icons/AppIcon.h
    ui/main_window/MainWindow.h
    ui/models/AssetLink.h
    ui/models/VehicleControlProfile.h
    ui/panels/AssetRosterPanel.h
    ui/panels/ControlPanel.h
    ui/panels/MapWorkspacePanel.h
    ui/panels/MissionSidebar.h
    ui/panels/RightSidebar.h
    ui/panels/TelemetryPanel.h
    ui/panels/VideoWorkspacePanel.h
    ui/shell/StatusStripWidget.h
    ui/shell/TopBarWidget.h
    ui/theme/UiTokens.h
    ui/widgets/ActionButtonGroup.h
    ui/widgets/MapWidget.h
)

set_source_files_properties(${E2C_BUNDLE_RESOURCES} PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources"
)

set(E2C_PROTO_SUBMODULE_DIR "${PROJECT_SOURCE_DIR}/proto")
set(E2C_PROTO_BASE_DIR "${E2C_PROTO_SUBMODULE_DIR}/proto")
set(E2C_UAV_TYPES_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/uav/common/types.proto")
set(E2C_UAV_PROTO_FILE "${E2C_PROTO_BASE_DIR}/platforms/uav/common/command.proto")

if(NOT EXISTS "${E2C_UAV_PROTO_FILE}" OR NOT EXISTS "${E2C_UAV_TYPES_PROTO_FILE}")
    message(FATAL_ERROR
        "Expected UAV proto files under ${E2C_PROTO_BASE_DIR}. "
        "Run `git submodule update --init --recursive` to fetch the proto submodule.")
endif()

set(E2C_QT_PROTO_STAGING_DIR "${CMAKE_CURRENT_BINARY_DIR}/qt_proto/uav")
set(E2C_QT_TYPES_PROTO_FILE "${E2C_QT_PROTO_STAGING_DIR}/types.proto")
set(E2C_QT_COMMAND_PROTO_FILE "${E2C_QT_PROTO_STAGING_DIR}/command.proto")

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
    FILES
        resources/icons/app_icon.jpg
)

target_include_directories(e2c_ui
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(e2c_ui
    PUBLIC
        e2c_drone_proto
        Qt6::Widgets
        Qt6::WebChannel
        Qt6::WebEngineWidgets
)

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
    WIN32_EXECUTABLE TRUE
    BUNDLE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
