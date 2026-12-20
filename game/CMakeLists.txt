add_executable(game src/main.cpp)

# Game modules go in this file set, for example player.cppm or level.cppm.
# target_sources(game
#     PRIVATE
#         FILE_SET CXX_MODULES FILES
#             player.cppm
# )

target_link_libraries(game PRIVATE
    ember::core
    ember::platform
    ember::render
)

# Ember's warning set. Without EMBER_WARNINGS_AS_ERRORS it does not add -Werror, which a
# game build keeps off by default.
ember_enable_warnings(game)
