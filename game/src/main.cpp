// Pablo: a 2D action platformer about Pablo, a masked wanderer in a leaf cloak who carries a
// stone hammer. For now: one test room, walking, jumping, dashing and swinging the hammer.
//
// Controls: arrows or A/D walk, Z or Space jumps, X swings the hammer, C dashes,
// Escape quits.
// Debug builds: F5 reads assets/ again (it also happens on its own when a file changes), and
// the key left of 1 shows the debug overlay.

import ember.assets;
import ember.common;
import ember.core;
import ember.debug;
import ember.ecs;
import ember.particles;
import ember.physics;
import ember.platform;
import ember.render;
import game.assets;
import game.effects;
import game.level;
import game.player;
import game.sprites;
import std;

namespace
{

using ember::core::Application;
using ember::core::Stage;
using ember::ecs::World;
using ember::platform::Input;
using ember::platform::Key;

constexpr ember::Color haze{26, 46, 40, 255};

void bind_keys(World& world)
{
    Input& input = world.resource<Input>();
    game::bind_player_keys(input);
    input.bind("quit", Key::Escape);
    input.bind("reload", Key::F5);
}

void handle_keys(World& world)
{
    const Input& input = world.resource<Input>();
    if (input.is_action_pressed("quit"))
    {
        world.resource<ember::core::EventBus>().publish(ember::core::ExitRequested{});
    }
    if (input.is_action_pressed("reload"))
    {
        game::reload_assets(world);
    }
}

#if GAME_DEBUG
// Numbers for tuning the movement, in the debug overlay's statistics
void show_player_stats(World& world)
{
    const game::Level* level = world.try_resource<game::Level>();
    if (level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    const auto& player = world.get<game::Player>(level->player);
    const auto& velocity = world.get<ember::ecs::Velocity>(level->player);
    auto& overlay = world.resource<ember::debug::DebugOverlay>();
    overlay.set_stat("velocity", std::format("{:.0f}, {:.0f}", velocity.value.x, velocity.value.y));
    overlay.set_stat("health", std::format("{}", player.health));
    overlay.set_stat("grounded", player.is_grounded ? "yes" : "no");
    if (const auto* animator = world.try_get<game::Animator>(player.sprite))
    {
        overlay.set_stat("animation", std::format("{} frame {}", animator->animation,
                                                  animator->frame));
    }
}
#endif

void register_components(ember::ecs::ComponentRegistry& registry)
{
    registry.register_component<game::Player>();
    registry.register_component<game::Animator>();
    registry.register_component<game::Interpolated>();
}

} // namespace

int main()
{
    Application app;
    register_components(app.world().resource<ember::ecs::ComponentRegistry>());
    // A fixed window size: the art is drawn for one screen pixel per texture pixel (see
    // README.md, "Art and the asset pipeline").
    app.add_plugin(ember::platform::PlatformPlugin{
        .settings = {.window = {.title = "Pablo", .width = 1280, .height = 720},
                     .clear_color = haze}});
    // Without a window there is nothing to play on; the plugin has already logged the reason.
    if (!app.is_running())
    {
        return 1;
    }
    app.add_plugin(ember::assets::AssetsPlugin{});
#if GAME_DEBUG
    app.add_plugin(game::GameAssetsPlugin{.settings = {.live_folder = GAME_ASSET_FOLDER}});
#else
    app.add_plugin(game::GameAssetsPlugin{});
#endif

    app.add_system(Stage::Startup, "bind_keys", bind_keys);
    app.add_system(Stage::Startup, "create_camera", game::create_camera);

    // Everything built from asset files checks for new files first, then the keys are read
    app.add_system(Stage::PreUpdate, "handle_keys", handle_keys);
    app.add_system(Stage::PreUpdate, "load_sprite_atlases", game::load_sprite_atlases);
    app.add_system(Stage::PreUpdate, "load_movement_tuning", game::load_movement_tuning);
    app.add_system(Stage::PreUpdate, "build_level", game::build_level);
    app.add_system(Stage::PreUpdate, "read_player_input", game::read_player_input);

    // The movement sets velocities before the physics step; positions are recorded after it
    // so that the sprites can be drawn between steps.
    app.add_system(Stage::FixedUpdate, "move_player", game::move_player);
    app.add_system(Stage::FixedUpdate, "strike_with_hammer", game::strike_with_hammer);
    app.add_plugin(ember::physics::PhysicsPlugin{});
    app.add_system(Stage::FixedUpdate, "record_body_positions", game::record_body_positions);
    app.add_system(Stage::FixedUpdate, "touch_thorns", game::touch_thorns);

    app.add_system(Stage::Update, "choose_player_animation", game::choose_player_animation);
    app.add_system(Stage::Update, "spawn_hammer_effects", game::spawn_hammer_effects);
    app.add_system(Stage::Update, "trail_dashes", game::trail_dashes);
    app.add_system(Stage::Update, "drift_wisps", game::drift_wisps);

    app.add_system(Stage::PostUpdate, "animate_sprites", game::animate_sprites);
    app.add_system(Stage::PostUpdate, "place_anchored_sprites", game::place_anchored_sprites);
    app.add_system(Stage::PostUpdate, "place_effects", game::place_effects);
    app.add_system(Stage::PostUpdate, "follow_player", game::follow_player);
    app.add_system(Stage::PostUpdate, "draw_level", game::draw_level);
#if GAME_DEBUG
    app.add_system(Stage::PostUpdate, "show_player_stats", show_player_stats);
#endif

    // The particle plugin simulates in Stage::Update after the game's systems, so the dash
    // trail's emitter is already in place. Stage::Render draws in the order the plugins are
    // added: the world, the particles of the spores and dashes and, in debug builds, the debug
    // overlay on top.
    app.add_plugin(ember::render::RenderPlugin{});
    app.add_plugin(ember::particles::ParticlePlugin{});
#if GAME_DEBUG
    app.add_plugin(ember::debug::DebugPlugin{});
#endif

    app.run();
    return 0;
}
