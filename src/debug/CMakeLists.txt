# Debug package (Java app.freerouting.debug): DebugControl, the engine's pause/step/delay control.
# Sits above the logger and the settings; FRLogger reaches it through logger::TraceDebugHook.

add_library(freerouting_debug STATIC
    DebugControl.cpp
)
target_include_directories(freerouting_debug PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(freerouting_debug PUBLIC freerouting_settings freerouting_logger)
