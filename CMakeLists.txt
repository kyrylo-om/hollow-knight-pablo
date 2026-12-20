cmake_minimum_required(VERSION 4.2)

# Ember needs these settings before the first project() call; it checks them and stops with
# the missing lines if they are absent. The UUID enables `import std;`, which CMake still
# marks as experimental. It is tied to the CMake version and must match the one in Ember.
set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "d0edc3af-4c50-42ea-a356-e2862fe7a444")
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_MODULE_STD ON)

project(hollow_knight_pablo
    VERSION 0.1.0
    LANGUAGES CXX
)

# Used by clangd and other tools for code navigation
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# C++26 static reflection. Goes after project(), because CMake checks the compiler there
# without -std=c++26, which GCC needs for this flag, and before Ember is added, because the
# std module and every module imported together must be built with the same flags.
string(APPEND CMAKE_CXX_FLAGS " -freflection")

# The engine is developed alongside the game, so the build follows Ember's main branch
# instead of a fixed commit. Each configure fetches the newest main; configure with
# -DFETCHCONTENT_UPDATES_DISCONNECTED=ON to work offline on the copy already downloaded.
# To build against a local checkout with unpushed changes, configure with
# -DFETCHCONTENT_SOURCE_DIR_EMBER=/path/to/ember-engine.
include(FetchContent)
FetchContent_Declare(ember
    GIT_REPOSITORY https://github.com/kyrylo-om/ember-engine.git
    GIT_TAG main
    GIT_SHALLOW TRUE
    # Builds only the Ember libraries the game links, not every engine module
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(ember)

add_subdirectory(game)
