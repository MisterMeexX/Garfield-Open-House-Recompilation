# Abhängigkeiten zeigen nur in eine Richtung: render -> world -> formats -> core
add_library(garfield_core STATIC
    core/file.cpp
)
target_include_directories(garfield_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(garfield_core PUBLIC garfield_options)

add_library(garfield_formats STATIC
    formats/ape_scene.cpp
    formats/cng_font.cpp
    formats/iso9660.cpp
    formats/mpeg2.cpp
    formats/mpeg2_tables.cpp
    formats/pss.cpp
    formats/speech_archive.cpp
    formats/text_table.cpp
    formats/collision_mesh.cpp
    formats/pak_archive.cpp
    formats/rw_animation.cpp
    formats/rw_clump.cpp
    formats/rw_common.cpp
    formats/rw_spline.cpp
    formats/rw_texture.cpp
    formats/rw_world.cpp
    formats/vag.cpp
)
target_link_libraries(garfield_formats PUBLIC garfield_core)

add_library(garfield_world STATIC
    world/arlene.cpp
    world/character.cpp
    world/climbing.cpp
    world/collision_world.cpp
    world/creatures.cpp
    world/doors.cpp
    world/errands.cpp
    world/motion.cpp
    world/odie.cpp
    world/balls.cpp
    world/decor.cpp
    world/movables.cpp
    world/save_state.cpp
    world/figure_animator.cpp
    world/locks.cpp
    world/pickups.cpp
    world/scenery.cpp
    world/static_model.cpp
    world/race.cpp
    world/script_objects.cpp
    world/explorer.cpp
    world/level.cpp
    world/level_catalog.cpp
    world/model_resolver.cpp
    world/walker.cpp
    world/world.cpp
)
target_link_libraries(garfield_world PUBLIC garfield_formats)

# Spielablauf ohne Fenster und Ton: Sprachen, Einstellungen, Menüs, Uhren, Aufgaben.
add_library(garfield_game STATIC
    game/arcade.cpp
    game/controls.cpp
    game/jigsaw.cpp
    game/jigsaw_cut.cpp
    game/language.cpp
    game/menu.cpp
    game/session.cpp
    game/settings.cpp
    game/speedrun.cpp
    game/tasks.cpp
    game/ui_text.cpp
)
target_link_libraries(garfield_game PUBLIC garfield_world)

# Plattformunabhängige Render-Daten; die Grafik-API liegt in apps/viewer.
add_library(garfield_render STATIC
    render/overlay.cpp
    render/scene_builder.cpp
)
target_link_libraries(garfield_render PUBLIC garfield_world)
