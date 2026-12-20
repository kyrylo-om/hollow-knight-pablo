module game.transition;

import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import game.level;
import game.player;
import game.screen;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Vec2;
using ember::ecs::Transform;
using ember::ecs::World;
using ember::platform::Graphics;

constexpr std::string_view atlas_name = "transition";
constexpr std::array<std::string_view, 3> stalk_names{"stalk_a", "stalk_b", "stalk_c"};
constexpr std::array<std::string_view, 2> leaf_names{"leaf_a", "leaf_b"};

/// Seconds in which the stalks cover the screen, stay and uncover it.
constexpr float close_time = 0.75f;
constexpr float hold_time = 0.15f;
constexpr float open_time = 0.85f;
/// Building a room takes a moment; the frame after it must not skip a part of the transition.
constexpr float longest_frame = 1.0f / 30.0f;
/// How late the last stalk starts, as a part of a single stalk's way.
constexpr float stagger = 0.9f;
/// Distance between two stalks; they are wider, so there is no gap between them.
constexpr float stalk_spacing = 104.0f;
/// Height of a stalk, with its slanted ends.
constexpr float stalk_height = 1000.0f;
/// Every other stalk is a little darker, so that they do not merge into one wall.
constexpr Color near_tint{255, 255, 255, 255};
constexpr Color far_tint{176, 190, 186, 255};
/// Fills the view behind the stalks while they cover it.
constexpr Color shade{4, 10, 9, 255};

constexpr int leaf_count = 34;

float ease_out(float t)
{
    const float left = 1.0f - t;
    return 1.0f - left * left * left;
}

float ease_in(float t)
{
    return t * t * t;
}

bool is_inside(const Exit& exit, Vec2 point)
{
    return point.x >= exit.x && point.x <= exit.x + exit.width && point.y >= exit.y &&
           point.y <= exit.y + exit.height;
}

// Which way he walks when he leaves through the exit; he comes in the other way.
float way_out(const Exit& exit)
{
    return exit.x + exit.width / 2.0f >= exit.arrive_x ? 1.0f : -1.0f;
}

// The keys have no effect while he walks through an exit.
void walk(Player& player, float direction)
{
    player.move = direction;
    player.is_jump_held = false;
    player.is_attack_held = false;
    player.is_heal_held = false;
    player.jump_buffer = 0.0f;
    player.attack_buffer = 0.0f;
    player.dash_buffer = 0.0f;
    player.gun_buffer = 0.0f;
    player.shoot_buffer = 0.0f;
    if (direction != 0.0f)
    {
        player.is_facing_left = direction < 0.0f;
    }
}

void draw_frame(Graphics& graphics, const SpriteAtlas& atlas, std::string_view name,
                ember::platform::TextureDraw draw)
{
    const AtlasAnimation* animation = atlas.find_animation(name);
    if (animation == nullptr || animation->frames.empty())
    {
        return;
    }
    const AtlasFrame& frame = atlas.file.frames[static_cast<std::size_t>(animation->frames[0])];
    draw.source = {.position = {frame.x, frame.y}, .size = {frame.width, frame.height}};
    graphics.draw_texture(atlas.texture, draw);
}

// How far a stalk is from the middle of the screen, as a part of its way: 1 before it comes
// in, 0 while it covers the screen and -1 after it has left on the other side.
// @param rank Place of the stalk from 0, the first to move, to 1, the last.
float stalk_offset(const Transition& transition, float rank)
{
    const auto part = [rank](float progress)
    {
        return std::clamp(progress * (1.0f + stagger) - rank * stagger, 0.0f, 1.0f);
    };
    return transition.phase == TransitionPhase::Closing
               ? 1.0f - ease_out(part(transition.time / close_time))
               : -ease_in(part((transition.time - hold_time) / open_time));
}

void draw_stalks(Graphics& graphics, const SpriteAtlas& atlas, const Transition& transition,
                 const ScreenFit& fit)
{
    const Vec2 view = fit.window / fit.menu_scale;
    const int count = static_cast<int>(std::ceil(view.x / stalk_spacing)) + 1;
    const float left = (view.x - static_cast<float>(count - 1) * stalk_spacing) / 2.0f;
    const float way = (view.y + stalk_height) / 2.0f;
    // The even stalks are behind the odd ones
    for (const int parity : {0, 1})
    {
        for (int i = parity; i < count; i += 2)
        {
            const float place = static_cast<float>(i) / static_cast<float>(count - 1);
            const float rank = transition.direction > 0.0f ? place : 1.0f - place;
            const float offset = stalk_offset(transition, rank) * way;
            if (std::abs(offset) >= way)
            {
                continue;
            }
            const bool is_from_above = parity == 0;
            const Vec2 center{left + static_cast<float>(i) * stalk_spacing,
                              view.y / 2.0f + (is_from_above ? -offset : offset)};
            draw_frame(graphics, atlas,
                       stalk_names[static_cast<std::size_t>(i) % stalk_names.size()],
                       {.position = center * fit.menu_scale,
                        .scale = {fit.menu_scale, fit.menu_scale},
                        .tint = is_from_above ? far_tint : near_tint,
                        .is_flipped_y = is_from_above});
        }
    }
}

// Leaves torn off by the stalks: each crosses the screen once during the whole transition, at
// its own height and speed, swaying and turning.
void draw_leaves(Graphics& graphics, const SpriteAtlas& atlas, const Transition& transition,
                 const ScreenFit& fit)
{
    const Vec2 view = fit.window / fit.menu_scale;
    const float time = transition.phase == TransitionPhase::Closing ? transition.time
                                                                    : close_time + transition.time;
    const float progress = time / (close_time + hold_time + open_time);
    std::mt19937 random{7}; // the same leaves in every frame
    std::uniform_real_distribution<float> unit{0.0f, 1.0f};
    for (int i = 0; i < leaf_count; ++i)
    {
        const float start = 0.45f * unit(random);
        const float speed = 1.8f + 0.9f * unit(random);
        const float height = unit(random);
        const float phase = 6.28f * unit(random);
        const float turn = 4.0f + 6.0f * unit(random);
        const float size = 0.6f + 0.9f * unit(random);
        const float way = (progress - start) * speed;
        if (way <= 0.0f || way >= 1.0f)
        {
            continue;
        }
        const float across = transition.direction > 0.0f ? way : 1.0f - way;
        const Vec2 center{-60.0f + (view.x + 120.0f) * across,
                          view.y * height + 46.0f * std::sin(time * 5.0f + phase) + 90.0f * way};
        draw_frame(graphics, atlas, leaf_names[static_cast<std::size_t>(i) % leaf_names.size()],
                   {.position = center * fit.menu_scale,
                    .scale = Vec2{size, size} * fit.menu_scale,
                    .rotation = (phase + time * turn) * transition.direction});
    }
}

// The view behind the stalks darkens at the end of their way, so that nothing shines through
// between them.
float shade_alpha(const Transition& transition)
{
    const float covered = transition.phase == TransitionPhase::Closing
                              ? transition.time / close_time
                              : 1.0f - (transition.time - hold_time) / open_time;
    return std::clamp((covered - 0.45f) / 0.5f, 0.0f, 1.0f);
}

} // namespace

void run_transition(World& world)
{
    if (world.try_resource<Transition>() == nullptr)
    {
        world.insert_resource(Transition{});
    }
    const Level* level = world.try_resource<Level>();
    if (level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    Transition& transition = world.resource<Transition>();
    transition.time += std::min(world.resource<ember::core::Time>().delta.count(), longest_frame);
    Player& player = world.get<Player>(level->player);
    const Vec2 position = world.get<Transform>(level->player).position;

    switch (transition.phase)
    {
        case TransitionPhase::Idle:
        {
            const auto exit = std::ranges::find_if(level->data.exits, [position](const Exit& e)
                                                   { return is_inside(e, position); });
            if (exit == level->data.exits.end() || player.health <= 0)
            {
                return;
            }
            transition = {
                .phase = TransitionPhase::Closing, .direction = way_out(*exit), .exit = *exit};
            walk(player, transition.direction);
            return;
        }
        case TransitionPhase::Closing:
            walk(player, transition.direction);
            if (transition.time >= close_time)
            {
                const Exit entry = enter_level(world, transition.exit);
                transition = {
                    .phase = TransitionPhase::Opening, .direction = -way_out(entry), .exit = entry};
                walk(world.get<Player>(level->player), 0.0f);
            }
            return;
        case TransitionPhase::Opening:
        {
            // He waits behind the stalks and walks in as they open
            const float left = (transition.exit.arrive_x - position.x) * transition.direction;
            const bool is_waiting = transition.time < hold_time;
            transition.has_arrived = transition.has_arrived || left <= 0.0f;
            if (!transition.has_arrived)
            {
                walk(player, is_waiting ? 0.0f : transition.direction);
            }
            if (transition.time >= hold_time + open_time)
            {
                transition.phase = TransitionPhase::Idle;
            }
            return;
        }
    }
}

void draw_transition(World& world)
{
    const Transition* transition = world.try_resource<Transition>();
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    if (transition == nullptr || transition->phase == TransitionPhase::Idle || atlases == nullptr)
    {
        return;
    }
    Graphics& graphics = world.resource<Graphics>();
    const ScreenFit& fit = world.resource<ScreenFit>();
    Color color = shade;
    color.a = static_cast<std::uint8_t>(255.0f * shade_alpha(*transition));
    graphics.draw_rect({.position = {}, .size = fit.window}, color);
    if (const SpriteAtlas* atlas = atlases->find(atlas_name))
    {
        draw_stalks(graphics, *atlas, *transition, fit);
        draw_leaves(graphics, *atlas, *transition, fit);
    }
}

} // namespace game
