module game.player;

import ember.assets;
import ember.common;
import ember.core;
import ember.debug;
import ember.ecs;
import ember.physics;
import ember.platform;
import ember.render;
import game.assets;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::Velocity;
using ember::ecs::World;

constexpr std::string_view tuning_file = "config/pablo.json";

/// Distance below the feet within which ground counts as under him. The physics keeps
/// resting bodies a hair apart, so this is a little more than zero.
constexpr float ground_probe = 3.0f;
/// The ground rays start this far inside the collider, so they never start in the ground.
constexpr float probe_start = 8.0f;
/// The rays run this far in from the sides, so a wall next to him is not ground.
constexpr float probe_inset = 3.0f;
/// Upward speed above which he is rising, not resting. The solver can leave a tiny speed.
constexpr float rising_speed = 1.0f;
/// Horizontal speed below which he counts as standing, for the animation.
constexpr float standing_speed = 30.0f;

/// The tuning in use and the asset version it was read from.
struct LoadedTuning
{
    MovementTuning tuning{};
    int version = -1;
};

const MovementTuning& tuning(const World& world)
{
    return world.resource<LoadedTuning>().tuning;
}

// While the debug console has the keyboard, typing must not move Pablo.
bool is_typing(const World& world)
{
    const auto* overlay = world.try_resource<ember::debug::DebugOverlay>();
    return overlay != nullptr && overlay->is_console_focused();
}

float approach(float value, float target, float step)
{
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

// Two short rays down from near the sides of his feet. The rays start inside his own
// collider, which raycasts skip, and only surfaces that face up count as ground.
bool is_on_ground(const World& world, Vec2 position)
{
    const float feet = position.y + player_size.y / 2.0f;
    const float side = player_size.x / 2.0f - probe_inset;
    for (const float x : {position.x - side, position.x + side})
    {
        const auto hit = ember::physics::raycast(world, {x, feet - probe_start},
                                                 {x, feet + ground_probe});
        if (hit && hit->normal.y < -0.5f)
        {
            return true;
        }
    }
    return false;
}

} // namespace

Entity spawn_player(World& world, Vec2 feet)
{
    const Vec2 center = feet - Vec2{0.0f, player_size.y / 2.0f};

    const Entity body = world.create();
    world.add<Transform>(body, {.position = center});
    world.add<Velocity>(body);
    // Friction 0 so he slides along walls instead of sticking to them; no gravity, because
    // move_player applies its own.
    world.add<ember::ecs::RigidBody>(body, {.type = ember::ecs::BodyType::Dynamic,
                                            .friction = 0.0f,
                                            .gravity_scale = 0.0f,
                                            .is_rotation_fixed = true});
    world.add<ember::ecs::Collider>(body,
                                    {.shape = ember::ecs::ColliderShape::Box, .size = player_size});
    world.add<Interpolated>(body, {.previous = center, .current = center});

    const Entity sprite = world.create();
    world.add<Transform>(sprite, {.position = center});
    world.add<ember::ecs::Sprite>(sprite, {.layer = ember::render::layer::world});
    world.add<Animator>(sprite, {.atlas = "pablo", .animation = "idle"});
    // The pivot of Pablo's frames is between his feet
    world.add<SpriteAnchor>(sprite, {.body = body, .offset = {0.0f, player_size.y / 2.0f}});

    world.add<Player>(body, {.sprite = sprite});
    return body;
}

void bind_player_keys(ember::platform::Input& input)
{
    using ember::platform::Key;
    input.bind("left", Key::Left);
    input.bind("left", Key::A);
    input.bind("right", Key::Right);
    input.bind("right", Key::D);
    input.bind("jump", Key::Z);
    input.bind("jump", Key::Space);
}

void load_movement_tuning(World& world)
{
    if (world.try_resource<LoadedTuning>() == nullptr)
    {
        world.insert_resource(LoadedTuning{});
    }
    LoadedTuning& loaded = world.resource<LoadedTuning>();
    const int version = world.resource<AssetVersion>().value;
    if (loaded.version == version)
    {
        return;
    }
    loaded.version = version;
    const std::optional<std::string_view> text =
        world.resource<ember::assets::AssetCatalog>().find_text(tuning_file);
    if (!text)
    {
        ember::core::log_warning("there is no {}; Pablo moves with the default tuning",
                                 tuning_file);
        loaded.tuning = {};
        return;
    }
    std::expected<MovementTuning, ember::JsonError> read = ember::Json::parse(*text).and_then(
        [](const ember::Json& json) { return ember::from_json<MovementTuning>(json); });
    if (!read)
    {
        // A typo while tuning keeps the last good values rather than resetting everything
        ember::core::log_error("{}: {}: {}; the last good tuning stays", tuning_file,
                               read.error().path, read.error().message);
        return;
    }
    loaded.tuning = *read;
}

void read_player_input(World& world)
{
    const ember::platform::Input& input = world.resource<ember::platform::Input>();
    const bool is_blocked = is_typing(world);
    const float buffer_time = tuning(world).jump_buffer_time;
    for (auto [entity, player] : world.view<Player>())
    {
        if (is_blocked)
        {
            player.move = 0.0f;
            player.is_jump_held = false;
            continue;
        }
        player.move = input.axis("left", "right");
        player.is_jump_held = input.is_action_down("jump");
        if (input.is_action_pressed("jump"))
        {
            player.jump_buffer = buffer_time;
        }
        if (player.move != 0.0f)
        {
            player.is_facing_left = player.move < 0.0f;
        }
    }
}

void move_player(World& world)
{
    const MovementTuning& t = tuning(world);
    const float dt = world.resource<ember::core::Time>().fixed_delta.count();
    for (auto [entity, player, transform, velocity] :
         world.view<Player, const Transform, Velocity>())
    {
        Vec2& v = velocity.value;

        const bool was_grounded = player.is_grounded;
        player.is_grounded = v.y > -rising_speed && is_on_ground(world, transform.position);
        if (player.is_grounded)
        {
            player.coyote = t.coyote_time;
            player.is_jumping = false;
            player.has_landed = player.has_landed || !was_grounded;
        }
        else
        {
            player.coyote = std::max(0.0f, player.coyote - dt);
        }

        // Walking: speed up toward the keys' direction, slow down faster than that, so
        // turning around is snappy.
        const bool is_pushing = player.move != 0.0f && v.x * player.move >= 0.0f;
        const float rate = player.is_grounded
                               ? (is_pushing ? t.ground_acceleration : t.ground_deceleration)
                               : (is_pushing ? t.air_acceleration : t.air_deceleration);
        v.x = approach(v.x, player.move * t.run_speed, rate * dt);

        // Jumping: a press shortly before landing or shortly after leaving a ledge counts
        if (player.jump_buffer > 0.0f && player.coyote > 0.0f)
        {
            v.y = -std::sqrt(2.0f * t.rise_gravity * t.jump_height);
            player.jump_buffer = 0.0f;
            player.coyote = 0.0f;
            player.is_grounded = false;
            player.is_jumping = true;
        }
        player.jump_buffer = std::max(0.0f, player.jump_buffer - dt);

        if (player.is_grounded)
        {
            // Standing: the ground carries him, no gravity needed
            v.y = 0.0f;
            continue;
        }
        float gravity = v.y < 0.0f ? t.rise_gravity : t.fall_gravity;
        if (player.is_jumping && v.y < 0.0f && !player.is_jump_held)
        {
            gravity *= t.jump_cut_factor;
        }
        else if (player.is_jump_held && std::abs(v.y) < t.apex_speed)
        {
            gravity *= t.apex_factor;
        }
        v.y = std::min(v.y + gravity * dt, t.max_fall_speed);
    }
}

void choose_player_animation(World& world)
{
    for (auto [entity, player, velocity] : world.view<Player, const Velocity>())
    {
        Animator* animator = world.try_get<Animator>(player.sprite);
        if (animator == nullptr)
        {
            continue;
        }
        animator->is_facing_left = player.is_facing_left;

        if (!player.is_grounded)
        {
            animator->play(velocity.value.y < 0.0f ? "jump" : "fall");
        }
        else
        {
            // Landing while standing still shows the landing; landing while walking goes
            // straight into the run, which feels more responsive.
            if (player.has_landed && player.move == 0.0f)
            {
                animator->restart("land");
            }
            const bool is_landing = animator->animation == "land" && !animator->is_finished;
            if (player.move != 0.0f || std::abs(velocity.value.x) > standing_speed)
            {
                animator->play("run");
            }
            else if (!is_landing)
            {
                animator->play("idle");
            }
        }
        player.has_landed = false;
    }
}

} // namespace game
