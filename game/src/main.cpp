// Pablo: a 2D action platformer about Pablo, a masked wanderer in a leaf cloak who carries a
// stone hammer. For now: a title screen with settings, two rooms, one of them with an arena
// that locks, walking, jumping, dashing and swinging the hammer.
//
// Controls: arrows or A/D walk, Z or Space jumps, X swings the hammer, C dashes, Escape
// pauses, F11 switches fullscreen.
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
import game.arena;
import game.assets;
import game.effects;
import game.hitboxes;
import game.hud;
import game.level;
import game.menu;
import game.orbs;
import game.petrovych;
import game.plants;
import game.player;
import game.screen;
import game.settings;
import game.sprites;
import game.title;
import game.transition;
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
    input.bind("reload", Key::F5);
}

void handle_keys(World& world)
{
    const Input& input = world.resource<Input>();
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
    // The settings are read before the window opens, so that it opens in the right mode.
    // The window opens at 1600×900, the size the art is drawn for (see README.md, "Art and the
    // asset pipeline"). It can be resized, and fullscreen shows the same view scaled to the
    // monitor; game.screen fits the view to any size.
    const game::Settings settings = game::load_settings();
    app.add_plugin(ember::platform::PlatformPlugin{
        .settings = {.window = {.title = "Pablo",
                                .width = static_cast<int>(game::view_size.x),
                                .height = static_cast<int>(game::view_size.y),
                                .is_resizable = true,
                                .is_fullscreen = settings.is_fullscreen},
                     .clear_color = haze}});
    // Without a window there is nothing to play on; the plugin has already logged the reason.
    if (!app.is_running())
    {
        return 1;
    }
    app.world().insert_resource(settings);
    game::apply_settings(app.world());
    app.add_plugin(ember::assets::AssetsPlugin{});
#if GAME_DEBUG
    app.add_plugin(game::GameAssetsPlugin{.settings = {.live_folder = GAME_ASSET_FOLDER}});
#else
    app.add_plugin(game::GameAssetsPlugin{});
#endif

    app.add_system(Stage::Startup, "bind_keys", bind_keys);
    app.add_system(Stage::Startup, "bind_menu_keys", game::bind_menu_keys);
    app.add_system(Stage::Startup, "create_camera", game::create_camera);

    // The systems of the game are wrapped so that the world stands still on the title screen
    // and in the pause menu; Pablo's idle animation goes on behind the title.
    using game::unless_paused;
    using game::while_playing;

    // The view is fitted to the window first. Everything built from asset files checks for
    // new files, then the keys are read: Pablo's first, then the menu's, so that the key that
    // closes the menu does not also make him jump.
    app.add_system(Stage::PreUpdate, "fit_screen", game::fit_screen);
    app.add_system(Stage::PreUpdate, "handle_keys", handle_keys);
#if GAME_DEBUG
    app.add_system(Stage::PreUpdate, "forget_frame_hitboxes",
                   unless_paused(game::forget_frame_hitboxes));
#endif
    app.add_system(Stage::PreUpdate, "load_sprite_atlases", game::load_sprite_atlases);
    app.add_system(Stage::PreUpdate, "load_movement_tuning", game::load_movement_tuning);
    app.add_system(Stage::PreUpdate, "load_petrovych_tuning", game::load_petrovych_tuning);
    app.add_system(Stage::PreUpdate, "load_gun_sounds", game::load_gun_sounds);
    app.add_system(Stage::PreUpdate, "build_level", game::build_level);
    app.add_system(Stage::PreUpdate, "read_player_input", while_playing(game::read_player_input));
    app.add_system(Stage::PreUpdate, "run_menu", game::run_menu);
    // After the keys are read, because it walks Pablo through the exits in their place
    app.add_system(Stage::PreUpdate, "run_transition", while_playing(game::run_transition));

    // The movement sets velocities before the physics step; positions are recorded after it
    // so that the sprites can be drawn between steps. While the game stands still, the bodies
    // are held in place before anything else moves them.
#if GAME_DEBUG
    app.add_system(Stage::FixedUpdate, "forget_step_hitboxes",
                   unless_paused(game::forget_step_hitboxes));
#endif
    app.add_system(Stage::FixedUpdate, "hold_bodies_still", game::hold_bodies_still);
    app.add_system(Stage::FixedUpdate, "move_player", while_playing(game::move_player));
    app.add_system(Stage::FixedUpdate, "strike_with_hammer",
                   while_playing(game::strike_with_hammer));
    app.add_system(Stage::FixedUpdate, "break_plants", while_playing(game::break_plants));
    app.add_system(Stage::FixedUpdate, "run_arena", while_playing(game::run_arena));
    app.add_system(Stage::FixedUpdate, "run_petrovych", while_playing(game::run_petrovych));
    app.add_plugin(ember::physics::PhysicsPlugin{});
    app.add_system(Stage::FixedUpdate, "record_body_positions",
                   while_playing(game::record_body_positions));
    app.add_system(Stage::FixedUpdate, "touch_thorns", while_playing(game::touch_thorns));

    app.add_system(Stage::Update, "choose_player_animation",
                   while_playing(game::choose_player_animation));
    app.add_system(Stage::Update, "spawn_hammer_effects",
                   while_playing(game::spawn_hammer_effects));
    app.add_system(Stage::Update, "trail_dashes", while_playing(game::trail_dashes));
    app.add_system(Stage::Update, "gather_charges", while_playing(game::gather_charges));
    app.add_system(Stage::Update, "move_debris", while_playing(game::move_debris));
    app.add_system(Stage::Update, "fire_orbs", while_playing(game::fire_orbs));
    app.add_system(Stage::Update, "fly_orbs", while_playing(game::fly_orbs));
    app.add_system(Stage::Update, "shoot_petrovych", while_playing(game::shoot_petrovych));
    app.add_system(Stage::Update, "drift_wisps", game::drift_wisps);

    app.add_system(Stage::PostUpdate, "animate_sprites", unless_paused(game::animate_sprites));
    app.add_system(Stage::PostUpdate, "place_anchored_sprites", game::place_anchored_sprites);
    app.add_system(Stage::PostUpdate, "place_effects", unless_paused(game::place_effects));
    app.add_system(Stage::PostUpdate, "follow_player", game::follow_player);
    app.add_system(Stage::PostUpdate, "draw_level", game::draw_level);
    app.add_system(Stage::PostUpdate, "draw_orbs", game::draw_orbs);
    app.add_system(Stage::PostUpdate, "track_health", unless_paused(game::track_health));
#if GAME_DEBUG
    app.add_system(Stage::PostUpdate, "show_player_stats", show_player_stats);
#endif

    // The particle plugin simulates in Stage::Update after the game's systems, so the dash
    // trail's emitter is already in place. Stage::Render draws in the order the systems are
    // added: the world, the particles of the spores and dashes, Pablo's masks and the bar of
    // the boss, the stalks between two rooms, the title scene over them while the title screen
    // is shown, the menu and, in debug builds, the debug overlay on top. Debug builds also
    // outline what can hurt over the particles.
    app.add_plugin(ember::render::RenderPlugin{});
    app.add_plugin(ember::particles::ParticlePlugin{});
#if GAME_DEBUG
    app.add_system(Stage::Render, "draw_hitboxes", game::draw_hitboxes);
#endif
    app.add_system(Stage::Render, "draw_hud", game::draw_hud);
    app.add_system(Stage::Render, "draw_transition", game::draw_transition);
    app.add_system(Stage::Render, "draw_title_scene", game::draw_title_scene);
    app.add_system(Stage::Render, "draw_menu", game::draw_menu);
#if GAME_DEBUG
    app.add_plugin(ember::debug::DebugPlugin{});
#endif

    app.run();
    return 0;
}
