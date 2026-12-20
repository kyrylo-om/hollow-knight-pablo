module game.arena;

import ember.common;
import ember.core;
import ember.ecs;
import game.level;
import game.player;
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

/// How far past the edge of the arena Pablo has to be before the gates shut, so that they do
/// not come up under him.
constexpr float lock_margin = 70.0f;
/// How much of the room past the gates the camera shows while they are shut.
constexpr float gate_margin = 110.0f;
/// Speed of a gate that shoots up, and of one that sinks back.
constexpr float shut_speed = 1300.0f;
constexpr float open_speed = 260.0f;
/// How far the camera shakes when a gate has shut and when it starts to open.
constexpr float shut_shake = 9.0f;
constexpr float open_shake = 4.0f;
/// Particles of dust thrown up by a gate as it breaks through the ground.
constexpr std::uint32_t dust_count = 26;

void throw_dust(World& world, const Gate& gate)
{
    world.get<ember::ecs::Emitter>(gate.dust).burst_count = dust_count;
}

void set_gates(World& world, bool is_shut)
{
    for (auto [entity, gate] : world.view<Gate>())
    {
        gate.is_shut = is_shut;
        throw_dust(world, gate);
    }
}

// What the camera shows while the arena is locked: the arena and a little more on both sides, so
// that the shut gates are in sight, and as high as the room.
Block locked_view(const LevelFile& data)
{
    float left = data.arena.area.x;
    float right = left + data.arena.area.width;
    for (const Block& gate : data.arena.gates)
    {
        left = std::min(left, gate.x);
        right = std::max(right, gate.x + gate.width);
    }
    const float room_right = data.bounds.x + data.bounds.width;
    Block view = data.bounds;
    view.x = std::max(left - gate_margin, data.bounds.x);
    view.width = std::min(right + gate_margin, room_right) - view.x;
    return view;
}

void move_gates(World& world, float dt)
{
    for (auto [entity, gate, transform, velocity] : world.view<Gate, const Transform, Velocity>())
    {
        const float target = gate.is_shut ? gate.shut_y : gate.shut_y + gate.depth;
        const float way = target - transform.position.y;
        // The last step ends exactly at the target
        velocity.value.y = std::clamp(way / dt, -shut_speed, open_speed);
        const bool is_moving = std::abs(way) > 0.5f;
        if (gate.is_moving && !is_moving && gate.is_shut)
        {
            shake_camera(world, shut_shake);
        }
        gate.is_moving = is_moving;
    }
}

} // namespace

void clear_arena(World& world)
{
    ArenaState* state = world.try_resource<ArenaState>();
    if (state == nullptr || state->phase != ArenaPhase::Locked)
    {
        return;
    }
    state->phase = ArenaPhase::Cleared;
    set_gates(world, false);
    shake_camera(world, open_shake);
}

void run_arena(World& world)
{
    if (world.try_resource<ArenaState>() == nullptr)
    {
        world.insert_resource(ArenaState{});
    }
    Level* level = world.try_resource<Level>();
    if (level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    ArenaState& state = world.resource<ArenaState>();
    if (state.visit != level->visit)
    {
        state = {.visit = level->visit};
    }

    const float dt = world.resource<ember::core::Time>().fixed_delta.count();
    const ArenaPlan& plan = level->data.arena;
    const Block& area = plan.area;
    if (area.width > 0.0f)
    {
        const Vec2 center = world.get<Transform>(level->player).position;
        const bool is_level = center.y >= area.y && center.y <= area.y + area.height;
        // How far he is from the nearer side of the area; negative outside it
        const float depth = std::min(center.x - area.x, area.x + area.width - center.x);
        const bool is_alive = world.get<Player>(level->player).health > 0;
        if (state.phase == ArenaPhase::Waiting && is_alive && is_level && depth >= lock_margin)
        {
            state.phase = ArenaPhase::Locked;
            state.locked_time = 0.0f;
            set_gates(world, true);
        }
        else if (state.phase == ArenaPhase::Locked)
        {
            state.locked_time += dt;
            if (depth < -player_size.x / 2.0f)
            {
                state.phase = ArenaPhase::Waiting;
                set_gates(world, false);
            }
            else if (plan.hold_time > 0.0f && state.locked_time >= plan.hold_time)
            {
                clear_arena(world);
            }
        }
        // The level may have been built again while the arena was locked, with its gates open
        for (auto [entity, gate] : world.view<Gate>())
        {
            gate.is_shut = state.phase == ArenaPhase::Locked;
        }
    }
    level->camera_area =
        state.phase == ArenaPhase::Locked ? locked_view(level->data) : level->data.bounds;
    move_gates(world, dt);
}

} // namespace game
