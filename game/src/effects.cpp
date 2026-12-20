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

/// The emitter of the particles that fly into a `Player` while he charges a whirl.
struct ChargeGather
{
    Entity player{};
    /// Picks where each frame's particles come from, all around him.
    std::minstd_rand random{};
};

/// The emitter of the faint particles that a charged `Player` gives off while he holds the
/// charge.
struct ChargeGlow
{
    Entity player{};
    /// Picks the place of each frame's particles on his body.
    std::minstd_rand random{};
};

// The charge gathers into his chest, a little above the middle of his collider
constexpr Vec2 heart{0.0f, -15.0f};
// The particles fly in only after the key has been held this long, so that a press that is
// only a swing shows none
constexpr float gather_delay = 0.1f;
// They start this far from his chest and all reach it at the end of their life, brightening
// and growing as they come
constexpr float gather_near = 55.0f;
constexpr float gather_far = 85.0f;
constexpr ember::ecs::Emitter gather_emitter{.emission_rate = 90.0f,
                                             .is_emitting = false,
                                             .lifetime = std::chrono::duration<float>{0.28f},
                                             .spread = 0.05f,
                                             .start_color = {190, 250, 180, 40},
                                             .end_color = {240, 255, 230, 235},
                                             .start_size = 2.5f,
                                             .end_size = 4.5f};
// Charged, he gives off a few dim flecks that rise slowly from his body and fade
constexpr ember::ecs::Emitter glow_emitter{.emission_rate = 20.0f,
                                           .is_emitting = false,
                                           .lifetime = std::chrono::duration<float>{0.8f},
                                           .min_speed = 8.0f,
                                           .max_speed = 30.0f,
                                           .direction = -std::numbers::pi_v<float> / 2.0f,
                                           .spread = 0.7f,
                                           .acceleration = {0.0f, -25.0f},
                                           .start_color = {220, 255, 210, 90},
                                           .end_color = {150, 220, 160, 0},
                                           .start_size = 3.0f,
                                           .end_size = 1.0f};
constexpr float glow_width = 12.0f;
constexpr std::uint32_t heal_flare_count = 18;

// Gives every `Player` an entity with the emitter and a `Follower` that names him, made the
// first time he is seen, because he appears after the level is built. Removes those whose
// player is gone.
template <typename Follower>
void follow_every_player(World& world, const char* name, const ember::ecs::Emitter& emitter,
                         unsigned seed)
{
    std::set<Entity> followed;
    std::vector<Entity> orphans;
    for (auto [entity, follower] : world.view<const Follower>())
    {
        if (world.is_alive(follower.player) && world.has<Player>(follower.player))
        {
            followed.insert(follower.player);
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
    std::vector<Entity> unfollowed;
    for (auto [entity, player] : world.view<const Player>())
    {
        if (!followed.contains(entity))
        {
            unfollowed.push_back(entity);
        }
    }
    for (const Entity player : unfollowed)
    {
        const Entity follower = world.create();
        world.add<ember::ecs::Name>(follower, {name});
        world.add<Transform>(follower, {.position = drawn_position(world, player)});
        world.add<ember::ecs::Emitter>(follower, emitter);
        world.add<Follower>(follower, {.player = player,
                                       .random = std::minstd_rand{player.index + seed}});
    }
}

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
    follow_every_player<DashTrail>(world, "dash trail", dash_emitter, 1);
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

void gather_charges(World& world)
{
    follow_every_player<ChargeGather>(world, "charge gather", gather_emitter, 2);
    follow_every_player<ChargeGlow>(world, "charge glow", glow_emitter, 3);

    // The particles of a frame all start at one point, so the point moves every frame
    for (auto [entity, gather, emitter, transform] :
         world.view<ChargeGather, ember::ecs::Emitter, Transform>())
    {
        const Player& player = world.get<Player>(gather.player);
        // Healing gathers the soul into him the same way
        emitter.is_emitting =
            (player.charge >= gather_delay && !player.is_charged) || player.focus >= gather_delay;
        std::uniform_real_distribution<float> angle{0.0f, 2.0f * std::numbers::pi_v<float>};
        std::uniform_real_distribution<float> distance{gather_near, gather_far};
        const float from = angle(gather.random);
        const float reach = distance(gather.random);
        transform.position = drawn_position(world, gather.player) + heart +
                             Vec2{std::cos(from), std::sin(from)} * reach;
        // Toward his chest, fast enough to get there at the end of their life
        emitter.direction = from + std::numbers::pi_v<float>;
        emitter.min_speed = reach / gather_emitter.lifetime.count();
        emitter.max_speed = emitter.min_speed;
    }

    for (auto [entity, glow, emitter, transform] :
         world.view<ChargeGlow, ember::ecs::Emitter, Transform>())
    {
        Player& player = world.get<Player>(glow.player);
        // The charge is lost when the key is let go, so charged means he still holds it
        emitter.is_emitting = player.is_charged;
        // A health that comes back flares up from his body
        emitter.burst_count = player.has_healed ? heal_flare_count : 0;
        player.has_healed = false;
        std::uniform_real_distribution<float> across{-glow_width, glow_width};
        std::uniform_real_distribution<float> height{trail_top, trail_bottom};
        transform.position =
            drawn_position(world, glow.player) + Vec2{across(glow.random), height(glow.random)};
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
