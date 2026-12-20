add_executable(game)

# Every file in assets/ is embedded into the executable with #embed, so the game runs on its
# own. The list is generated from the folder: a new file needs no code, and the build notices
# it on its own (CONFIGURE_DEPENDS). Files whose name starts with "." or "_" stay out, such as
# editor backups and scratch files.
set(game_asset_folder "${PROJECT_SOURCE_DIR}/assets")
file(GLOB_RECURSE game_asset_files CONFIGURE_DEPENDS LIST_DIRECTORIES false
    "${game_asset_folder}/*")
list(FILTER game_asset_files EXCLUDE REGEX "/[._][^/]*$")
list(FILTER game_asset_files EXCLUDE REGEX "/[._][^/]*/")
list(SORT game_asset_files)

set(EMBEDDED_ARRAYS "")
set(EMBEDDED_ENTRIES "")
set(index 0)
foreach(file IN LISTS game_asset_files)
    file(RELATIVE_PATH name "${game_asset_folder}" "${file}")
    string(APPEND EMBEDDED_ARRAYS
        "constexpr unsigned char file_${index}[] = {\n#embed \"${file}\" if_empty(0)\n};\n")
    string(APPEND EMBEDDED_ENTRIES "    EmbeddedFile{\"${name}\", file_${index}},\n")
    math(EXPR index "${index} + 1")
endforeach()
set(embedded_source "${CMAKE_CURRENT_BINARY_DIR}/embedded_assets.cpp")
configure_file(embedded_assets.cpp.in "${embedded_source}" @ONLY)
# Rebuilds the embedded files when one of them changes
set_source_files_properties("${embedded_source}" PROPERTIES OBJECT_DEPENDS "${game_asset_files}")

target_sources(game
    PRIVATE
        src/main.cpp
        src/arena.cpp
        src/assets.cpp
        src/effects.cpp
        src/hitboxes.cpp
        src/hud.cpp
        src/level.cpp
        src/menu.cpp
        src/orbs.cpp
        src/petrovych.cpp
        src/plants.cpp
        src/player.cpp
        src/screen.cpp
        src/settings.cpp
        src/sprites.cpp
        src/transition.cpp
        src/title.cpp
        "${embedded_source}"
    PRIVATE
        FILE_SET CXX_MODULES FILES
            src/arena.cppm
            src/assets.cppm
            src/effects.cppm
            src/hitboxes.cppm
            src/hud.cppm
            src/level.cppm
            src/menu.cppm
            src/orbs.cppm
            src/petrovych.cppm
            src/plants.cppm
            src/player.cppm
            src/screen.cppm
            src/settings.cppm
            src/sprites.cppm
            src/transition.cppm
            src/title.cppm
)

target_link_libraries(game PRIVATE
    ember::assets
    ember::core
    ember::debug
    ember::particles
    ember::physics
    ember::platform
    ember::render
)

target_compile_definitions(game PRIVATE
    # Debug builds read assets/ from here while they run, so changed files show up at once
    GAME_ASSET_FOLDER="${game_asset_folder}"
    # Debug builds: live assets, the debug overlay and its statistics
    GAME_DEBUG=$<CONFIG:Debug>
)

# The C++ library of GCC 16 is linked into the executable, so a game built in the container
# also runs on systems whose own libstdc++ is older (it would stop with "GLIBCXX_3.4.36 not
# found"). The rest is the C library and the X11, OpenGL and sound libraries of the system.
target_link_options(game PRIVATE -static-libstdc++ -static-libgcc)

# Ember's warning set. Without EMBER_WARNINGS_AS_ERRORS it does not add -Werror, which a
# game build keeps off by default.
ember_enable_warnings(game)
