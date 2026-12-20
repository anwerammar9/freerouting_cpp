if(BUILD_TESTS)
    add_subdirectory(data)

    if(EXISTS data/geometry_tile_test.cpp)
        add_executable(geometry_tile_test data/geometry_tile_test.cpp)
        target_include_directories(geometry_tile_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(geometry_tile_test PRIVATE
            freerouting_geometry
            freerouting_datastructures
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME geometry_tile_test COMMAND geometry_tile_test)
    endif()

    if(EXISTS data/geometry_polyline_area_test.cpp)
        add_executable(geometry_polyline_area_test data/geometry_polyline_area_test.cpp)
        target_include_directories(geometry_polyline_area_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(geometry_polyline_area_test PRIVATE
            freerouting_geometry
            freerouting_datastructures
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME geometry_polyline_area_test COMMAND geometry_polyline_area_test)
    endif()

    if(EXISTS data/geometry_regular_tile_shape_test.cpp)
        add_executable(geometry_regular_tile_shape_test data/geometry_regular_tile_shape_test.cpp)
        target_include_directories(geometry_regular_tile_shape_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(geometry_regular_tile_shape_test PRIVATE
            freerouting_geometry
            freerouting_datastructures
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME geometry_regular_tile_shape_test COMMAND geometry_regular_tile_shape_test)
    endif()

    if(EXISTS data/datastructures_shape_tree_test.cpp)
        add_executable(datastructures_shape_tree_test data/datastructures_shape_tree_test.cpp)
        target_include_directories(datastructures_shape_tree_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(datastructures_shape_tree_test PRIVATE
            freerouting_datastructures
            freerouting_geometry
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME datastructures_shape_tree_test COMMAND datastructures_shape_tree_test)
    endif()

    if(EXISTS data/board_shape_search_tree_test.cpp)
        add_executable(board_shape_search_tree_test data/board_shape_search_tree_test.cpp)
        target_include_directories(board_shape_search_tree_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(board_shape_search_tree_test PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        )
        add_test(NAME board_shape_search_tree_test COMMAND board_shape_search_tree_test)
    endif()

    if(EXISTS data/geometry_line_segment_test.cpp)
        add_executable(geometry_line_segment_test data/geometry_line_segment_test.cpp)
        target_include_directories(geometry_line_segment_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(geometry_line_segment_test PRIVATE
            freerouting_geometry
            freerouting_datastructures
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME geometry_line_segment_test COMMAND geometry_line_segment_test)
    endif()

    if(EXISTS data/geometry_direction_test.cpp)
        add_executable(geometry_direction_test data/geometry_direction_test.cpp)
        target_include_directories(geometry_direction_test PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(geometry_direction_test PRIVATE
            freerouting_geometry
            freerouting_datastructures
            freerouting_logger
            freerouting_constants
        )
        add_test(NAME geometry_direction_test COMMAND geometry_direction_test)
    endif()

    # ---- gtest-based companion tests for compiled autoroute classes ----
    set(AUTOROUTE_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutorouteBatchLoop_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/BatchAutorouter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/BatchOptimizer_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/BoardHistory_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutorouteAirlineCalculator_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutorouteDiagnostic_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutorouteAttemptState_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutorouteEngine_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/AutoroutePassRunner_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/BoardUpdateStrategy_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/CompleteExpansionRoom_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/CompleteFreeSpaceExpansionRoom_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/DestinationDistance_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/DrillPage_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ExpansionDoor_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/DrillPageArray_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ExpansionDrill_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ExpandableObject_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/Connection_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/FoundConnectionInserter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/FoundConnectionLocator_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/IncompleteFreeSpaceExpansionRoom_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ItemAutorouteInfo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ItemRouteResult_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/ItemSelectionStrategy_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/MazeRipupResolver_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/MazeExpansionEngine_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/MazeSearchAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/MazeSearchElement_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/MazeTraceShover_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/NamedAlgorithm_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/NamedAlgorithmType_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/PerformanceProfiler_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/RoutingBoardAutoroute_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/RoutingBoardFanout_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/RoutingFailureLog_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/Sorted45DegreeRoomNeighbours_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/SortedOrthogonalRoomNeighbours_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/SortedRoomNeighbours_test.cpp
        ${CMAKE_SOURCE_DIR}/src/autoroute/TaskState_test.cpp
    )

    foreach(test_src IN LISTS AUTOROUTE_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_autoroute,freerouting_board,freerouting_scoring,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants,freerouting_settings,freerouting_drc>
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for the settings classes ----
    set(SETTINGS_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/settings/AutorouterSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/FanoutSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/GlobalSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/GlobalSettingsCli_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/Json_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/LayerSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/OptimizerScoreSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/OptimizerSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/RouterScoreSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/RouterSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/RoutingCostSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/SettingsFieldTable_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/SettingsMerger_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/sources/DefaultSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/settings/sources/SettingsSources_test.cpp
    )

    foreach(test_src IN LISTS SETTINGS_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            freerouting_settings
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for compiled board classes ----
    set(BOARD_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/board/ItemIdGenerator_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ItemInfoPrinter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/PrintableShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ItemSelectionFilter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ObstacleArea_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ObstacleAreaSubclass_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ShapeSearchTree_complete_shape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ShapeSearchTree_tie_pin_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/CalcFromSide_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/CalcShapeAndFromSide_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ComponentOutline_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/OptViaAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ForcedViaAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Pin_center_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Pin_swap_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Pin_shape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Package_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Padstacks_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/BoardLibrary_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/LogicalPart_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Component_test.cpp
        ${CMAKE_SOURCE_DIR}/src/rules/ClearanceMatrix_test.cpp
        ${CMAKE_SOURCE_DIR}/src/rules/BoardRules_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/PullTightAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/RoutingBoard_stubs_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Trace_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ItemContacts_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ShoveTraceAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/RoutingBoardForcedTrace_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/RoutingBoardFacade_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/RoutingBoard_ownership_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Item_order_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ItemIsRoutable_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/BoardItemType_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Padstack_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/Via_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/NormalContactsCache_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/PolylineTraceChange_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/PolylineTraceConnectionShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ForcedPadAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/MoveDrillItemAlgo_test.cpp
        ${CMAKE_SOURCE_DIR}/src/core/scoring/BoardStatistics_test.cpp
        ${CMAKE_SOURCE_DIR}/src/core/BoardFileDetails_test.cpp
    )

    foreach(test_src IN LISTS BOARD_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_board,freerouting_autoroute,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_settings>
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for compiled interactive classes ----
    set(INTERACTIVE_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/interactive/NetIncompletes_test.cpp
        ${CMAKE_SOURCE_DIR}/src/interactive/RatsNest_test.cpp
    )

    foreach(test_src IN LISTS INTERACTIVE_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_interactive,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants,freerouting_settings>
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for compiled drc classes ----
    set(DRC_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/drc/DesignRulesChecker_test.cpp
    )

    foreach(test_src IN LISTS DRC_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_drc,freerouting_interactive,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants,freerouting_settings>
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for compiled designforms classes ----
    set(DESIGNFORMS_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/DsnReader_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ShapeSearchTree45Degree_test.cpp
        ${CMAKE_SOURCE_DIR}/src/board/ShapeSearchTree90Degree_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/SessionWriter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/SesReader_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/SpecctraDsnStreamReader_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/ParserShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/ShapeWrite_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/WriteScopeParameter_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/CoordinateTransform_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/Parser_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/Circuit_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/Structure_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/AutorouteSettings_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/NetList_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/NetClass_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/Network_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/ParserWiring_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/Library_test.cpp
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/parser/ParserComponent_test.cpp
    )

    foreach(test_src IN LISTS DESIGNFORMS_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
            GTest::gtest_main
        )
        target_compile_definitions(${test_name} PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
        gtest_discover_tests(${test_name})
    endforeach()

    # ---- gtest-based companion tests for compiled geometry classes ----
    set(GEOMETRY_TEST_SOURCES
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/IntBox_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/IntOctagon_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/IntVector_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Circle_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Point_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/TileShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/ConvexTileShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Polyline_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/FloatLine_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/LineSegment_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/PolygonShape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/CircleArea_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Area_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Shape_test.cpp
        ${CMAKE_SOURCE_DIR}/src/geometry/planar/Rational_test.cpp
    )

    foreach(test_src IN LISTS GEOMETRY_TEST_SOURCES)
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name} ${test_src})
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
        )
        target_link_libraries(${test_name} PRIVATE
            $<LINK_GROUP:RESCAN,freerouting_geometry,freerouting_datastructures,freerouting_logger,freerouting_constants>
            GTest::gtest_main
        )
        gtest_discover_tests(${test_name})
    endforeach()

    add_executable(ArrayStack_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/ArrayStack_test.cpp
    )
    target_include_directories(ArrayStack_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(ArrayStack_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(ArrayStack_test)

    add_executable(BigIntAux_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/BigIntAux_test.cpp
    )
    target_include_directories(BigIntAux_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(BigIntAux_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(BigIntAux_test)

    add_executable(IdentifierType_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/IdentifierType_test.cpp
    )
    target_include_directories(IdentifierType_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(IdentifierType_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(IdentifierType_test)

    add_executable(JavaHashMapOrder_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/JavaHashMapOrder_test.cpp
    )
    target_include_directories(JavaHashMapOrder_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(JavaHashMapOrder_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(JavaHashMapOrder_test)

    add_executable(FRLogger_test
        ${CMAKE_SOURCE_DIR}/src/logger/FRLogger_test.cpp
    )
    target_include_directories(FRLogger_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(FRLogger_test PRIVATE
        freerouting_logger
        GTest::gtest_main
    )
    gtest_discover_tests(FRLogger_test)

    add_executable(DebugControl_test ${CMAKE_SOURCE_DIR}/src/debug/DebugControl_test.cpp)
    target_include_directories(DebugControl_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(DebugControl_test PRIVATE freerouting_debug GTest::gtest_main)
    gtest_discover_tests(DebugControl_test)

    add_executable(TraceEvent_test
        ${CMAKE_SOURCE_DIR}/src/logger/TraceEvent_test.cpp
    )
    target_include_directories(TraceEvent_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(TraceEvent_test PRIVATE
        $<LINK_GROUP:RESCAN,freerouting_logger,freerouting_geometry,freerouting_datastructures,freerouting_core>
        GTest::gtest_main
    )
    gtest_discover_tests(TraceEvent_test)

    add_executable(JavaFormat_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/JavaFormat_test.cpp
    )
    target_include_directories(JavaFormat_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(JavaFormat_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(JavaFormat_test)

    add_executable(IndentFileWriter_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/IndentFileWriter_test.cpp
    )
    target_include_directories(IndentFileWriter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(IndentFileWriter_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(IndentFileWriter_test)

    add_executable(FileFilter_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/FileFilter_test.cpp
    )
    target_include_directories(FileFilter_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(FileFilter_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(FileFilter_test)

    add_executable(Observers_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/Observers_test.cpp
    )
    target_include_directories(Observers_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(Observers_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(Observers_test)

    add_executable(JavaRandom_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/JavaRandom_test.cpp
    )
    target_include_directories(JavaRandom_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(JavaRandom_test PRIVATE
        GTest::gtest_main
    )
    gtest_discover_tests(JavaRandom_test)

    add_executable(PlanarDelaunayTriangulation_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/PlanarDelaunayTriangulation_test.cpp
    )
    target_include_directories(PlanarDelaunayTriangulation_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(PlanarDelaunayTriangulation_test PRIVATE
        freerouting_datastructures
        freerouting_geometry
        freerouting_logger
        GTest::gtest_main
    )
    gtest_discover_tests(PlanarDelaunayTriangulation_test)

    add_executable(IdGenerator_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/IdGenerator_test.cpp
    )
    target_include_directories(IdGenerator_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(IdGenerator_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(IdGenerator_test)

    add_executable(UndoableObjects_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/UndoableObjects_test.cpp
    )
    target_include_directories(UndoableObjects_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(UndoableObjects_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(UndoableObjects_test)

    add_executable(Stoppable_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/Stoppable_test.cpp
    )
    target_include_directories(Stoppable_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(Stoppable_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(Stoppable_test)

    add_executable(Timespan_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/Timespan_test.cpp
    )
    target_include_directories(Timespan_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(Timespan_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(Timespan_test)

    add_executable(TimeLimit_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/TimeLimit_test.cpp
    )
    target_include_directories(TimeLimit_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(TimeLimit_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(TimeLimit_test)

    add_executable(ContentEpoch_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/ContentEpoch_test.cpp
    )
    target_include_directories(ContentEpoch_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(ContentEpoch_test PRIVATE
        freerouting_datastructures
        GTest::gtest_main
    )
    gtest_discover_tests(ContentEpoch_test)

    add_executable(ProgressThrottler_test
        ${CMAKE_SOURCE_DIR}/src/core/ProgressThrottler_test.cpp
    )
    target_include_directories(ProgressThrottler_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(ProgressThrottler_test PRIVATE
        freerouting_core
        GTest::gtest_main
    )
    gtest_discover_tests(ProgressThrottler_test)

    add_executable(MinAreaTree_test
        ${CMAKE_SOURCE_DIR}/src/datastructures/MinAreaTree_test.cpp
    )
    target_include_directories(MinAreaTree_test PRIVATE
        ${CMAKE_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(MinAreaTree_test PRIVATE
        $<LINK_GROUP:RESCAN,freerouting_datastructures,freerouting_geometry,freerouting_logger,freerouting_core,freerouting_constants>
        GTest::gtest_main
    )
    gtest_discover_tests(MinAreaTree_test)

    # ---- management (HeadlessBoardManager) ----
    add_executable(HeadlessBoardManager_test ${CMAKE_SOURCE_DIR}/src/management/HeadlessBoardManager_test.cpp)
    target_include_directories(HeadlessBoardManager_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(HeadlessBoardManager_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(HeadlessBoardManager_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(HeadlessBoardManager_test)

    add_executable(BoardLoader_test ${CMAKE_SOURCE_DIR}/src/management/BoardLoader_test.cpp)
    target_include_directories(BoardLoader_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(BoardLoader_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(BoardLoader_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(BoardLoader_test)

    add_executable(MultiOutputGenerator_test ${CMAKE_SOURCE_DIR}/src/designforms/MultiOutputGenerator_test.cpp)
    target_include_directories(MultiOutputGenerator_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(MultiOutputGenerator_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(MultiOutputGenerator_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(MultiOutputGenerator_test)

    add_executable(RoutingJobScheduler_test ${CMAKE_SOURCE_DIR}/src/management/RoutingJobScheduler_test.cpp)
    target_include_directories(RoutingJobScheduler_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RoutingJobScheduler_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RoutingJobScheduler_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RoutingJobScheduler_test PROPERTIES TIMEOUT 600)

    add_executable(RoutingJob_test ${CMAKE_SOURCE_DIR}/src/core/RoutingJob_test.cpp)
    target_include_directories(RoutingJob_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RoutingJob_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RoutingJob_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RoutingJob_test)

    add_executable(RandomUuid_test ${CMAKE_SOURCE_DIR}/src/core/RandomUuid_test.cpp)
    target_include_directories(RandomUuid_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RandomUuid_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RandomUuid_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RandomUuid_test)

    # ---- management: job timeout monitor (Java RoutingJobSchedulerActionThread) ----
    add_executable(RoutingJobSchedulerActionThread_test
        ${CMAKE_SOURCE_DIR}/src/management/RoutingJobSchedulerActionThread_test.cpp)
    target_include_directories(RoutingJobSchedulerActionThread_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RoutingJobSchedulerActionThread_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    gtest_discover_tests(RoutingJobSchedulerActionThread_test)

    add_executable(ThreadActionListener_test ${CMAKE_SOURCE_DIR}/src/management/ThreadActionListener_test.cpp)
    target_include_directories(ThreadActionListener_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(ThreadActionListener_test PRIVATE GTest::gtest_main)
    gtest_discover_tests(ThreadActionListener_test)

    # ---- RoutingPipeline on a real board (T415) ----
    add_executable(RoutingPipeline_test ${CMAKE_SOURCE_DIR}/src/autoroute/RoutingPipeline_test.cpp)
    target_include_directories(RoutingPipeline_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RoutingPipeline_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RoutingPipeline_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RoutingPipeline_test PROPERTIES TIMEOUT 600)

    # ---- BatchFanout on real boards vs the Java oracle (T410/T411) ----
    add_executable(BatchFanout_test ${CMAKE_SOURCE_DIR}/src/autoroute/BatchFanout_test.cpp)
    target_include_directories(BatchFanout_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(BatchFanout_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(BatchFanout_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(BatchFanout_test PROPERTIES TIMEOUT 900)

    # ---- PolylineTrace pin connection restrictions on a real board (T611f) ----
    add_executable(PolylineTracePinConnection_test ${CMAKE_SOURCE_DIR}/src/board/PolylineTracePinConnection_test.cpp)
    target_include_directories(PolylineTracePinConnection_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(PolylineTracePinConnection_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(PolylineTracePinConnection_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(PolylineTracePinConnection_test)

    # ---- HeadlessBoardManager settings overrides after load vs the Java oracle (T124b) ----
    add_executable(HeadlessBoardManagerSettings_test
        ${CMAKE_SOURCE_DIR}/src/management/HeadlessBoardManagerSettings_test.cpp)
    target_include_directories(HeadlessBoardManagerSettings_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(HeadlessBoardManagerSettings_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(HeadlessBoardManagerSettings_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(HeadlessBoardManagerSettings_test)

    # ---- RulesReader on loaded boards vs the Java oracle (T204a) ----
    add_executable(RulesReader_test
        ${CMAKE_SOURCE_DIR}/src/designforms/specctra/RulesReader_test.cpp)
    target_include_directories(RulesReader_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RulesReader_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RulesReader_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RulesReader_test)

    # ---- RouterSettings.applyBoardSpecificOptimizations on real boards vs the Java oracle (T307) ----
    add_executable(RouterSettingsBoardOptimizations_test
        ${CMAKE_SOURCE_DIR}/src/settings/RouterSettingsBoardOptimizations_test.cpp)
    target_include_directories(RouterSettingsBoardOptimizations_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(RouterSettingsBoardOptimizations_test PRIVATE
        freerouting_management
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(RouterSettingsBoardOptimizations_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(RouterSettingsBoardOptimizations_test)

    # ---- Full settings source ladder (default < json < dsn < ses < env < cli) vs the Java oracle (T306) ----
    add_executable(SettingsMergeOracle_test
        ${CMAKE_SOURCE_DIR}/src/settings/sources/SettingsMergeOracle_test.cpp)
    target_include_directories(SettingsMergeOracle_test PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src)
    target_link_libraries(SettingsMergeOracle_test PRIVATE
        $<LINK_GROUP:RESCAN,freerouting_designforms,freerouting_settings,freerouting_board,freerouting_autoroute,freerouting_scoring,freerouting_drc,freerouting_interactive,freerouting_core,freerouting_datastructures,freerouting_geometry,freerouting_rules,freerouting_logger,freerouting_constants>
        GTest::gtest_main
    )
    target_compile_definitions(SettingsMergeOracle_test PRIVATE FREEROUTING_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data")
    gtest_discover_tests(SettingsMergeOracle_test)

    # ---- DSN reader parity: every tests/data board against the Java oracle JSON (T117/T118) ----
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME DsnReaderJavaOracle
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/dsn_counts_compare.py
                    $<TARGET_FILE:freerouting> ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/dsn_counts_compare)
        set_tests_properties(DsnReaderJavaOracle PROPERTIES TIMEOUT 600)
        if(FREEROUTING_SANITIZE)
            # Sanitized loads are ~14x slower (Issue208: 348 s under ASan), keep every board in the run (T618).
            set_tests_properties(DsnReaderJavaOracle PROPERTIES TIMEOUT 1800 ENVIRONMENT DSN_COUNTS_TIMEOUT=900)
        endif()
    endif()

    # ---- Routing parity: the full-route SES equals the Java 2.1 SES byte for byte (T619) ----
    # Expected files: tests/data/expected/parity/<board>.java21.ses, made by tools/parity_regen.sh. The script
    # tests/parity/compare_ses.cmake routes the DSN with `-mt 1` and prints the first differing line on a mismatch.
    # RUN_SERIAL: TraceTightener stops after 1000 ms per call, so CPU contention changes the routes.
    # Label `parity` so that builds that distort timing (sanitizers are 2-15x slower, T618) can leave the tests
    # out with `ctest -LE parity`; `slow` marks the ones above ~20 s (`ctest -L parity -LE slow` is the fast set).
    function(add_ses_compare_test p_name p_board p_expected p_reference p_timeout)
        math(EXPR script_timeout "${p_timeout} - 10")
        add_test(NAME ${p_name}
            COMMAND ${CMAKE_COMMAND}
                    -DFREEROUTING=$<TARGET_FILE:freerouting>
                    -DDSN=${CMAKE_SOURCE_DIR}/tests/data/${p_board}.dsn
                    -DEXPECTED=${CMAKE_SOURCE_DIR}/tests/data/expected/parity/${p_expected}
                    -DREFERENCE=${p_reference}
                    -DWORK_DIR=${CMAKE_BINARY_DIR}/parity/${p_name}
                    -DTIMEOUT=${script_timeout}
                    -P ${CMAKE_SOURCE_DIR}/tests/parity/compare_ses.cmake)
        set_tests_properties(${p_name} PROPERTIES
            LABELS "parity;${ARGN}"
            RUN_SERIAL TRUE
            TIMEOUT ${p_timeout})
    endfunction()
    function(add_parity_test p_board p_timeout)
        add_ses_compare_test(Parity.${p_board} ${p_board} ${p_board}.java21.ses "java-2.1" ${p_timeout} ${ARGN})
    endfunction()
    # Regression tests: boards where the C++ route does not match Java 2.1 yet. The expected file is the C++'s
    # own SES (<board>.cpp.ses, made by `tools/parity_regen.sh --cpp`), so the test catches any change to the route,
    # e.g. a speed-up that is not route-neutral. Label `regression` besides `parity` (same timing sensitivity).
    # When the board reaches Java parity, replace the test with add_parity_test and drop the .cpp.ses file.
    function(add_regression_test p_board p_timeout)
        add_ses_compare_test(Regression.${p_board} ${p_board} ${p_board}.cpp.ses "c++-baseline" ${p_timeout}
                             regression ${ARGN})
    endfunction()

    # ---- DRC mode report vs the Java 2.1 report (T701): tests/data/expected/drc/<board>.java21.drc.json ----
    function(add_drc_report_test p_board)
        set(session_arg)
        if(ARGN)
            set(session_arg -DSES=${ARGN})
        endif()
        add_test(NAME DrcReport.${p_board}
            COMMAND ${CMAKE_COMMAND}
                    -DFREEROUTING=$<TARGET_FILE:freerouting>
                    -DDSN=${CMAKE_SOURCE_DIR}/tests/data/${p_board}.dsn
                    ${session_arg}
                    -DEXPECTED=${CMAKE_SOURCE_DIR}/tests/data/expected/drc/${p_board}.java21.drc.json
                    -DWORK_DIR=${CMAKE_BINARY_DIR}/drc_report/${p_board}
                    -P ${CMAKE_SOURCE_DIR}/tests/parity/compare_drc.cmake)
        set_tests_properties(DrcReport.${p_board} PROPERTIES TIMEOUT 120)
    endfunction()
    add_drc_report_test(Issue026-J2_reference ${CMAKE_SOURCE_DIR}/tests/data/expected/parity/Issue026-J2_reference.java21.ses)
    add_drc_report_test(Issue103-Board-Routed)

    add_parity_test(Issue143-rpi_splitter 120)
    add_parity_test(Issue558-dev-board 120)
    add_parity_test(Issue026-J2_reference 120)
    add_parity_test(Issue155-CH376_MCP795_Module 120)
    add_parity_test(Issue034-Green14SegLED 300 slow)
    # 4 layers; a regression test against the C++'s own SES until the merge of the T809 speed-ups with T610d/e (T624).
    add_parity_test(Issue508-DAC2020_bm11 300 slow)
endif()
