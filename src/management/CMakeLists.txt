# Management package CMakeLists

add_library(freerouting_management STATIC
    BoardLoader.cpp
    CompositeBoardInput.cpp
    HeadlessBoardManager.cpp
    RoutingJobScheduler.cpp
    RoutingJobSchedulerActionThread.cpp
    SessionManager.cpp
)

# Java management.TextManager is used from below the management layer (board item texts,
# PrintableShape, BatchOptimizer, ProfileSettings), so it is its own leaf-ish library.
add_library(freerouting_text STATIC TextManager.cpp)
# No link dependency: the Timespan wrapper in TextManager.h is inline (its callers link datastructures).

target_link_libraries(freerouting_management PUBLIC freerouting_core freerouting_logger freerouting_designforms freerouting_board freerouting_drc freerouting_text freerouting_autoroute)