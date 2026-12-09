# Von Betrachter und Spiel gemeinsam genutzt: Direct3D 11, XAudio2, Laufmodus, Figuren.
add_library(garfield_platform STATIC
    audio.cpp
    cast.cpp
    d3d_renderer.cpp
    images.cpp
    inventory_icons.cpp
    video_player.cpp
    walk_mode.cpp
)
target_include_directories(garfield_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(garfield_platform PUBLIC garfield_render d3d11 dxgi d3dcompiler xaudio2 windowscodecs ole32)
target_compile_definitions(garfield_platform PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
