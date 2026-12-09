add_executable(garfield_game_app WIN32
    main.cpp
    arcade_scene.cpp
    assets.cpp
    game_app.cpp
    hud.cpp
    input.cpp
    launcher.cpp
    selftest.cpp
)
set_target_properties(garfield_game_app PROPERTIES OUTPUT_NAME garfield)
target_link_libraries(garfield_game_app PRIVATE garfield_platform garfield_game xinput winmm comdlg32 comctl32 shell32 user32 gdi32)
