module game.effects;

import ember.common;
import ember.core;
import ember.ecs;
import ember.render;
import game.player;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::World;

// Behind Pablo, so that sparks from a wall next to him do not cover his face
constexpr int effect_layer = ember::render::layer::world - 1;

/// The emitter of the particles that a `Player` leaves behind while he dashes.
struct DashTrail
{
    Entity player{};
    /// Whether he was dashing in the last frame, to find the frame a dash starts in.
    bool was_dashing = false;
    /// Picks the place of each frame's particles, so they cover his body instead of one line.
    std::minstd_rand random{};
};

// Particles of a dash: pale green flecks of his leaf cloak, the colors of the spores, that
// drift up a little and fade
constexpr ember::ecs::Emitter dash_emitter{.emission_rate = 140.0f,
                                           .is_emitting = false,
                                           .lifetime = std::chrono::duration<float>{0.4f},
                                           .acceleration = {0.0f, -30.0f},
                                           .start_color = {230, 250, 215, 210},
                                           .end_color = {130, 200, 140, 0},
                                           .start_size = 5.0f,
                                           .end_size = 1.0f};
// The trail falls back behind him slowly; the puff where a dash starts flies further and wider
constexpr float trail_min_speed = 15.0f;
constexpr float trail_max_speed = 70.0f;
constexpr float trail_spread = 0.5f;
constexpr std::uint32_t puff_count = 18;
constexpr float puff_min_speed = 60.0f;
constexpr float puff_max_speed = 220.0f;
constexpr float puff_spread = 0.8f;
// Where on his body the particles come from, from the center of his collider: his cloak, from
// the shoulders down to the knees, and a little behind his middle
constexpr float trail_top = -30.0f;
constexpr float trail_bottom = 40.0f;
constexpr float trail_back = 12.0f;

Vec2 rotated(Vec2 v, float angle)
{
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

void spawn_hammer_effects(World& world)
{
    for (const HammerStruck& hit : world.resource<ember::core::EventBus>().read<HammerStruck>())
    {
        const Entity effect = world.create();
        world.add<ember::ecs::Name>(effect, {"hammer sparks"});
        // The frames are drawn for the ground, whose normal points up
        const float rotation =
            std::atan2(hit.normal.y, hit.normal.x) + std::numbers::pi_v<float> / 2.0f;
        world.add<Transform>(effect, {.position = hit.point, .rotation = rotation});
        world.add<ember::ecs::Sprite>(effect, {.layer = effect_layer});
        world.add<Animator>(effect, {.atlas = "impact", .animation = "strike"});
        world.add<Effect>(effect, {.point = hit.point});
    }
}

void trail_dashes(World& world)
{
    // Pablo appears after the level is built, so his trail is made the first time he is seen
    std::set<Entity> trailed;
    std::vector<Entity> orphans;
    for (auto [entity, trail] : world.view<const DashTrail>())
    {
        if (world.is_alive(trail.player) && world.has<Player>(trail.player))
        {
            trailed.insert(trail.player);
        }
        else
        {
            orphans.push_back(entity);
        }
    }
    for (const Entity entity : orphans)
    {
        world.destroy(entity);
    }
    std::vector<Entity> untrailed;
    for (auto [entity, player] : world.view<const Player>())
    {
        if (!trailed.contains(entity))
        {
            untrailed.push_back(entity);
        }
    }
    for (const Entity player : untrailed)
    {
        const Entity trail = world.create();
        world.add<ember::ecs::Name>(trail, {"dash trail"});
        world.add<Transform>(trail, {.position = drawn_position(world, player)});
        world.add<ember::ecs::Emitter>(trail, dash_emitter);
        world.add<DashTrail>(trail, {.player = player,
                                     .random = std::minstd_rand{player.index + 1}});
    }

    for (auto [entity, trail, emitter, transform] :
         world.view<DashTrail, ember::ecs::Emitter, Transform>())
    {
        const Player& player = world.get<Player>(trail.player);
        const bool is_dashing = player.dash_left > 0.0f;
        const bool has_started = is_dashing && !trail.was_dashing;
        trail.was_dashing = is_dashing;

        // The particles of a frame all start at one point, so the point moves every frame
        const float back = player.is_facing_left ? 1.0f : -1.0f;
        std::uniform_real_distribution<float> height{trail_top, trail_bottom};
        std::uniform_real_distribution<float> behind{0.0f, trail_back};
        transform.position =
            drawn_position(world, trail.player) + Vec2{back * behind(trail.random),
                                                       height(trail.random)};

        // Speed and direction only matter when a particle is emitted, so the puff can have
        // its own without a second emitter
        emitter.is_emitting = is_dashing;
        emitter.direction = player.is_facing_left ? 0.0f : std::numbers::pi_v<float>;
        emitter.burst_count = has_started ? puff_count : 0;
        emitter.min_speed = has_started ? puff_min_speed : trail_min_speed;
        emitter.max_speed = has_started ? puff_max_speed : trail_max_speed;
        emitter.spread = has_started ? puff_spread : trail_spread;
    }
}

void place_effects(World& world)
{
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    if (atlases == nullptr)
    {
        return;
    }
    std::vector<Entity> finished;
    for (auto [entity, effect, animator, transform] :
         world.view<const Effect, const Animator, Transform>())
    {
        const SpriteAtlas* atlas = atlases->find(animator.atlas);
        // Without its sheet an effect would never end
        if (animator.is_finished || atlas == nullptr || animator.frame < 0)
        {
            finished.push_back(entity);
            continue;
        }
        const AtlasFrame& frame = atlas->file.frames[static_cast<std::size_t>(animator.frame)];
        const Vec2 to_center{frame.width / 2.0f - frame.pivot_x,
                             frame.height / 2.0f - frame.pivot_y};
        transform.position = effect.point + rotated(to_center, transform.rotation);
    }
    for (const Entity entity : finished)
    {
        world.destroy(entity);
    }
}

} // namespace game
