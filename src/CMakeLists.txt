set(E2C_SOURCES
    app/main.cpp
    ui/main_window/MainWindow.cpp
    ui/panels/AssetRosterPanel.cpp
    ui/panels/ControlPanel.cpp
    ui/panels/MapWorkspacePanel.cpp
    ui/panels/RightSidebar.cpp
    ui/panels/TelemetryPanel.cpp
    ui/shell/StatusStripWidget.cpp
    ui/shell/TopBarWidget.cpp
    ui/widgets/MapWidget.cpp
)

set(E2C_HEADERS
    application/vehicle/VehicleCommandApi.h
    domain/mission/MissionItem.h
    domain/navigation/GeoPoint.h
    ui/main_window/MainWindow.h
    ui/panels/AssetRosterPanel.h
    ui/panels/ControlPanel.h
    ui/panels/MapWorkspacePanel.h
    ui/panels/RightSidebar.h
    ui/panels/TelemetryPanel.h
    ui/shell/StatusStripWidget.h
    ui/shell/TopBarWidget.h
    ui/widgets/MapWidget.h
)

qt_add_executable(${PROJECT_NAME}
    ${E2C_SOURCES}
    ${E2C_HEADERS}
)

target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        Qt6::Widgets
        Qt6::WebEngineWidgets
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    BUNDLE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
