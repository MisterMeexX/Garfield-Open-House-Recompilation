# Die Tests arbeiten nur mit selbst erzeugten Daten, nie mit Spieldateien.
add_executable(garfield_tests
    test_main.cpp
    character_test.cpp
    formats_test.cpp
    world_test.cpp
    render_test.cpp
    walk_test.cpp
    doors_test.cpp
    scenery_test.cpp
    quest_test.cpp
    odie_test.cpp
    arcade_test.cpp
    decor_test.cpp
    props_test.cpp
    game_test.cpp
    iso_test.cpp
    video_test.cpp
)
target_link_libraries(garfield_tests PRIVATE garfield_render garfield_game)
add_test(NAME garfield_tests COMMAND garfield_tests)
