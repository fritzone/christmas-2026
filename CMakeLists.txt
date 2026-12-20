cmake_minimum_required(VERSION 3.20)
project(Christmas3D LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# The song, the lyrics and the fonts are compiled into the executable as
# Win32 resources, so the finished program is a single self-contained file.
set(CHR3D_MUSIC_FILE    "${CMAKE_CURRENT_SOURCE_DIR}/Hearth_and_Hoar_Frost.mp3")
set(CHR3D_LYRICS_FILE   "${CMAKE_CURRENT_SOURCE_DIR}/Hearth_and_Hoar_Frost.txt")
# Only the font the show actually uses is baked in. The others are still in
# fonts/ -- to bring one back, add it here, give it an id in resources.rc.in
# and src/resources.h, and name it in res::fontByName.
set(CHR3D_FONT_MATHILDA "${CMAKE_CURRENT_SOURCE_DIR}/fonts/MathildaDEMO.otf")
foreach(asset CHR3D_MUSIC_FILE CHR3D_LYRICS_FILE CHR3D_FONT_MATHILDA)
    if(NOT EXISTS "${${asset}}")
        message(FATAL_ERROR "Missing embedded asset: ${${asset}}")
    endif()
endforeach()
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/res/resources.rc.in"
               "${CMAKE_CURRENT_BINARY_DIR}/resources.rc" @ONLY)

# The .rc only names these files; the resource compiler is what reads them.
# Without saying so, editing the lyrics or swapping the song leaves the old
# copy baked into the executable and nothing rebuilds.
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/resources.rc" PROPERTIES
    OBJECT_DEPENDS "${CHR3D_MUSIC_FILE};${CHR3D_LYRICS_FILE};${CHR3D_FONT_MATHILDA}")

add_executable(Christmas3D WIN32
    ${CMAKE_CURRENT_BINARY_DIR}/resources.rc
    src/audio.cpp
    src/recorder.cpp
    src/show.cpp
    src/text.cpp
    src/resources.cpp
    src/main.cpp
    src/gl46.cpp
    src/window.cpp
    src/shader.cpp
    src/mesh.cpp
    src/tree.cpp
    src/renderer.cpp
    src/image_png.cpp
)

target_include_directories(Christmas3D PRIVATE src)

if(MSVC)
    target_compile_options(Christmas3D PRIVATE /W4 /wd4201 /wd4244 /wd4267 /permissive- /MP)
    target_compile_definitions(Christmas3D PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    # Keep a console attached so the seed / diagnostics are visible, while still
    # being a windowed app (WinMain-less: we use a real main()).
    target_link_options(Christmas3D PRIVATE "/SUBSYSTEM:CONSOLE")
endif()

target_link_libraries(Christmas3D PRIVATE
    opengl32 gdi32 user32 shell32
    mfplat mfreadwrite mfuuid ole32 shlwapi winmm)

# The shaders are loaded from disk at runtime (F5 hot-reloads them). Point the
# binary at the source tree, and also copy them next to the exe for shipping.
target_compile_definitions(Christmas3D PRIVATE
    CHR3D_SHADER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/shaders"
    CHR3D_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# A separate always-run target: editing a shader must refresh the deployed copy
# even when no C++ source changed and the exe is not relinked.
add_custom_target(Christmas3DShaders ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
            "$<TARGET_FILE_DIR:Christmas3D>/shaders"
    COMMENT "Copying shaders next to the executable")
add_dependencies(Christmas3DShaders Christmas3D)
