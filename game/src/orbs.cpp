module game.orbs;

import ember.common;
import ember.core;
import ember.ecs;
import ember.physics;
import ember.render;
import game.hitboxes;
import game.plants;
import game.player;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Vec2;
using ember::ecs::Emitter;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::World;
using Seconds = std::chrono::duration<float>;

constexpr float pi = std::numbers::pi_v<float>;

/// An orb in flight, or one that has burst and whose trail is still fading. Its entity has
/// the emitter of the trail.
struct Orb
{
    /// Where the orb is. The emitter moves around it, so the trail is thick.
    Vec2 position{};
    Vec2 velocity{};
    /// Seconds it has flown, for the flicker of its glow.
    float age = 0.0f;
    /// Seconds it still flies before it bursts on its own.
    float flight_left = 0.0f;
    /// Seconds until the entity goes, once it has burst: its trail fades meanwhile.
    float fade_left = 0.0f;
    bool has_burst = false;
    /// Picks where each frame's sparks of the trail come from.
    std::minstd_rand random{};
};

/// The sparks of a burst, which fly from one point. Its entity has their emitter.
struct Burst
{
    Vec2 point{};
    /// Seconds since the burst, for its flash.
    float age = 0.0f;
    /// Seconds until the entity goes, when the last of its sparks have faded.
    float left = 0.0f;
    /// Whether the flash is drawn at this burst; one of its emitters has it.
    bool has_flash = false;
};

/// The dice of the orbs: the spread of the shots and the seeds of the trails.
struct OrbDice
{
    std::minstd_rand random{20261220};
};

// An orb flies about one screen wide, fast enough to follow but not to miss
constexpr float orb_speed = 1300.0f;
constexpr float flight_time = 0.9f;
// Shots fired fast do not all fly in one line
constexpr float aim_spread = 0.035f;

// The glow of an orb: rings from a dim, wide halo to its white-hot heart, in the colors of the
// muzzle flash. It flickers fast, and a streak behind it shows where it flies.
struct Ring
{
    float radius = 0.0f;
    Color color{};
};
constexpr std::array orb_rings{
    Ring{20.0f, {255, 120, 30, 40}},
    Ring{14.0f, {255, 150, 50, 80}},
    Ring{9.5f, {255, 200, 100, 190}},
    Ring{5.5f, {255, 245, 210, 255}},
};
constexpr float flicker_rate = 45.0f;
constexpr float flicker = 0.12f;
constexpr float streak_length = 34.0f;
constexpr float streak_width = 7.0f;
constexpr Color streak_color{255, 180, 80, 110};
// Over Pablo, so an orb leaving the barrel is in front of the gun
constexpr int orb_layer = ember::render::layer::world + 1;

// The trail: many small sparks that start around the orb, drift a little and burn out from
// gold to red
constexpr Emitter trail_emitter{.emission_rate = 650.0f,
                                .lifetime = Seconds{0.4f},
                                .min_speed = 15.0f,
                                .max_speed = 110.0f,
                                .spread = pi,
                                .acceleration = {0.0f, -40.0f},
                                .start_color = {255, 225, 150, 235},
                                .end_color = {230, 70, 20, 0},
                                .start_size = 5.0f,
                                .end_size = 1.0f};
// How far around the orb the sparks of the trail start
constexpr float trail_width = 7.0f;

// A burst: a shower of fast sparks that fall as they fade, and a cloud of slow, large embers
// that rise
constexpr Emitter spark_emitter{.emission_rate = 0.0f,
                                .burst_count = 320,
                                .is_emitting = false,
                                .lifetime = Seconds{0.6f},
                                .min_speed = 140.0f,
                                .max_speed = 680.0f,
                                .spread = pi,
                                .acceleration = {0.0f, 650.0f},
                                .start_color = {255, 240, 190, 255},
                                .end_color = {255, 80, 20, 0},
                                .start_size = 5.0f,
                                .end_size = 1.0f};
constexpr Emitter ember_emitter{.emission_rate = 0.0f,
                                .burst_count = 140,
                                .is_emitting = false,
                                .lifetime = Seconds{0.9f},
                                .min_speed = 20.0f,
                                .max_speed = 220.0f,
                                .spread = pi,
                                .acceleration = {0.0f, -70.0f},
                                .start_color = {255, 210, 130, 210},
                                .end_color = {190, 50, 20, 0},
                                .start_size = 10.0f,
                                .end_size = 2.0f};
// Against a surface the sparks fly off it, within this angle of its normal
constexpr float surface_spread = 1.4f;
// What a burst breaks: the plants this far around it
constexpr float blast_radius = 75.0f;
// The wake of an orb shears grass this far from it; the barrel is higher than any grass
constexpr float wake_radius = 62.0f;
// How far around the barrel plants break when he fires among them
constexpr float barrel_radius = 12.0f;
// The flash: a disc that grows and fades quickly
constexpr float flash_time = 0.16f;
constexpr float flash_start_radius = 14.0f;
constexpr float flash_end_radius = 62.0f;
constexpr Color flash_color{255, 225, 160, 200};

std::minstd_rand& dice(World& world)
{
    if (world.try_resource<OrbDice>() == nullptr)
    {
        world.insert_resource(OrbDice{});
    }
    return world.resource<OrbDice>().random;
}

// Starts the sparks of a burst at `point`. `normal` points out of the surface hit, or is zero
// for a burst in the air.
void burst(World& world, Vec2 point, Vec2 normal)
{
    const bool is_on_surface = normal.x != 0.0f || normal.y != 0.0f;
    // Off the surface a little, so that the sparks do not start inside it
    const Vec2 start = point + normal * 4.0f;
    bool has_flash = true;
    for (const auto& [name, settings] :
         {std::pair{"orb burst sparks", spark_emitter}, std::pair{"orb burst embers", ember_emitter}})
    {
        Emitter emitter = settings;
        if (is_on_surface)
        {
            emitter.direction = std::atan2(normal.y, normal.x);
            emitter.spread = surface_spread;
        }
        const Entity entity = world.create();
        world.add<ember::ecs::Name>(entity, {name});
        world.add<Transform>(entity, {.position = start});
        world.add<Emitter>(entity, emitter);
        world.add<Burst>(entity, {.point = start,
                                  .left = settings.lifetime.count(),
                                  .has_flash = has_flash});
        has_flash = false;
    }
    strike_plants(world, {.from = point, .to = point, .radius = blast_radius}, point.x);
}

// Ends the flight of an orb: it bursts and stops leaving a trail, whose sparks fade before the
// entity goes
void end_flight(World& world, Orb& orb, Emitter& emitter, Vec2 point, Vec2 normal)
{
    orb.has_burst = true;
    orb.position = point;
    orb.fade_left = trail_emitter.lifetime.count();
    emitter.is_emitting = false;
    burst(world, point, normal);
}

Color faded(Color color, float part)
{
    color.a = static_cast<std::uint8_t>(static_cast<float>(color.a) * std::clamp(part, 0.0f, 1.0f));
    return color;
}

} // namespace

void fire_orbs(World& world)
{
    for (const GunFired& shot : world.resource<ember::core::EventBus>().read<GunFired>())
    {
        strike_plants(world,
                      {.from = shot.from, .to = shot.muzzle, .radius = barrel_radius},
                      shot.from.x);
        // A wall between him and the muzzle takes the shot at once
        const auto hit = ember::physics::raycast(world, shot.from, shot.muzzle);
        show_hitbox(world, shot.from, hit ? hit->point : shot.muzzle, 0.0f, Victim::Enemies,
                    HitboxTime::Flash);
        if (hit && !world.has<Player>(hit->entity))
        {
            world.resource<ember::core::EventBus>().publish(
                OrbStruck{.target = hit->entity, .point = hit->point});
            burst(world, hit->point, hit->normal);
            continue;
        }
        std::minstd_rand& random = dice(world);
        std::uniform_real_distribution<float> turn{-aim_spread, aim_spread};
        const float angle = std::atan2(shot.direction.y, shot.direction.x) + turn(random);

        const Entity entity = world.create();
        world.add<ember::ecs::Name>(entity, {"gun orb"});
        world.add<Transform>(entity, {.position = shot.muzzle});
        world.add<Emitter>(entity, trail_emitter);
        world.add<Orb>(entity, {.position = shot.muzzle,
                                .velocity = Vec2{std::cos(angle), std::sin(angle)} * orb_speed,
                                .flight_left = flight_time,
                                .random = std::minstd_rand{random()}});
    }
}

void fly_orbs(World& world)
{
    const float dt = world.resource<ember::core::Time>().delta.count();
    std::vector<Entity> gone;

    // Moved first and burst after, because bursting adds entities
    struct Hit
    {
        Entity orb{};
        Vec2 point{};
        Vec2 normal{};
    };
    std::vector<Hit> hits;
    // The ways flown in this frame, for the grass under them
    std::vector<std::pair<Vec2, Vec2>> ways;
    for (auto [entity, orb, transform] : world.view<Orb, Transform>())
    {
        if (orb.has_burst)
        {
            orb.fade_left -= dt;
            if (orb.fade_left <= 0.0f)
            {
                gone.push_back(entity);
            }
            continue;
        }
        orb.age += dt;
        const Vec2 next = orb.position + orb.velocity * dt;
        // It flies through Pablo, who may run into his own shots
        const auto hit = ember::physics::raycast(world, orb.position, next);
        const bool is_blocked = hit && !world.has<Player>(hit->entity);
        const Vec2 end = is_blocked ? hit->point : next;
        show_hitbox(world, orb.position, end, 0.0f, Victim::Enemies, HitboxTime::Frame);
        const std::optional<Vec2> bamboo = find_bamboo(world, orb.position, end);
        ways.emplace_back(orb.position, bamboo.value_or(end));
        if (bamboo)
        {
            hits.push_back({entity, *bamboo, {}});
            continue;
        }
        if (is_blocked)
        {
            world.resource<ember::core::EventBus>().publish(
                OrbStruck{.target = hit->entity, .point = hit->point});
            hits.push_back({entity, hit->point, hit->normal});
            continue;
        }
        orb.position = next;
        orb.flight_left -= dt;
        if (orb.flight_left <= 0.0f)
        {
            hits.push_back({entity, next, {}});
            continue;
        }
        // The particles of a frame all start at one point, so the point moves every frame
        std::uniform_real_distribution<float> around{-trail_width, trail_width};
        transform.position = orb.position + Vec2{around(orb.random), around(orb.random)};
    }
    for (const auto& [from, to] : ways)
    {
        cut_grass(world, {.from = from, .to = to, .radius = wake_radius}, from.x);
    }
    for (const Hit& hit : hits)
    {
        Orb& orb = world.get<Orb>(hit.orb);
        Emitter& emitter = world.get<Emitter>(hit.orb);
        world.get<Transform>(hit.orb).position = hit.point;
        end_flight(world, orb, emitter, hit.point, hit.normal);
    }

    for (auto [entity, burst] : world.view<Burst>())
    {
        burst.age += dt;
        burst.left -= dt;
        if (burst.left <= 0.0f)
        {
            gone.push_back(entity);
        }
    }
    for (const Entity entity : gone)
    {
        world.destroy(entity);
    }
}

void draw_orbs(World& world)
{
    auto* shapes = world.try_resource<ember::render::ShapeQueue>();
    if (shapes == nullptr)
    {
        return;
    }
    for (auto [entity, orb] : world.view<const Orb>())
    {
        if (orb.has_burst)
        {
            continue;
        }
        const float speed = std::hypot(orb.velocity.x, orb.velocity.y);
        const Vec2 backward = speed > 0.0f ? orb.velocity * (-1.0f / speed) : Vec2{};
        shapes->add({.geometry = ember::render::LineShape{.from = orb.position,
                                                          .to = orb.position +
                                                                backward * streak_length,
                                                          .thickness = streak_width},
                     .color = streak_color,
                     .layer = orb_layer});
        const float size = 1.0f + flicker * std::sin(orb.age * flicker_rate);
        for (const Ring& ring : orb_rings)
        {
            shapes->add({.geometry = ember::render::CircleShape{.center = orb.position,
                                                                .radius = ring.radius * size},
                         .color = ring.color,
                         .layer = orb_layer});
        }
    }
    for (auto [entity, burst] : world.view<const Burst>())
    {
        if (!burst.has_flash || burst.age >= flash_time)
        {
            continue;
        }
        const float part = burst.age / flash_time;
        const float radius = flash_start_radius + (flash_end_radius - flash_start_radius) * part;
        shapes->add({.geometry = ember::render::CircleShape{.center = burst.point,
                                                            .radius = radius},
                     .color = faded(flash_color, 1.0f - part),
                     .layer = orb_layer});
        shapes->add({.geometry = ember::render::CircleShape{.center = burst.point,
                                                            .radius = radius * 0.45f},
                     .color = faded(Color{255, 250, 235, 255}, 1.0f - part),
                     .layer = orb_layer});
    }
}

} // namespace game
