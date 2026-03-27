set(E2C_SOURCES
    app/main.cpp
    ui/main_window/MainWindow.cpp
)

set(E2C_HEADERS
    application/vehicle/VehicleCommandApi.h
    domain/mission/MissionItem.h
    domain/navigation/GeoPoint.h
    ui/main_window/MainWindow.h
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
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    BUNDLE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
