module game.plants;

import ember.common;
import ember.core;
import ember.ecs;
import ember.render;
import game.level;
import game.player;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Rect;
using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::World;

constexpr float pi = std::numbers::pi_v<float>;

constexpr std::string_view debris_atlas = "debris";
// In front of the platforms, behind Pablo
constexpr int debris_layer = ember::render::layer::world - 2;

/// How many pieces a plant breaks into.
struct Pieces
{
    std::string_view plant;
    int stalks = 0;
    int leaves = 0;
    int blades = 0;
    int buds = 0;
};
constexpr std::array pieces_of_plants{
    Pieces{.plant = "bamboo_clump", .stalks = 9, .leaves = 16},
    Pieces{.plant = "bamboo_young", .stalks = 5, .leaves = 10},
    Pieces{.plant = "bamboo_thin", .stalks = 3, .leaves = 6},
    Pieces{.plant = "bamboo_small", .stalks = 2, .leaves = 6},
    Pieces{.plant = "grass", .blades = 8},
    Pieces{.plant = "grass_tall", .blades = 13},
    Pieces{.plant = "glow_sprouts", .blades = 3, .buds = 3},
};
/// Any other plant.
constexpr Pieces other_pieces{.plant = {}, .leaves = 3};

/// The part of a picture's width that counts as the plant; the rest is tips of leaves.
constexpr float solid_width = 0.7f;

constexpr float gravity = 1700.0f;
/// Gravity and drag, per second, of leaves and blades.
constexpr float light_gravity = 420.0f;
constexpr float light_drag = 2.6f;
/// How fast leaves sway to the sides, and how often.
constexpr float sway_speed = 55.0f;
constexpr float sway_rate = 6.0f;
/// The part of the speed that is left after a bounce, along the surface and away from it.
constexpr float slide = 0.6f;
constexpr float bounce = 0.38f;
/// A piece that lands more slowly than this stays there.
constexpr float rest_speed = 70.0f;
/// Pieces that rest in the moss sink into it a little.
constexpr float sink = 3.0f;
/// A slow frame must not carry a piece through the ground.
constexpr float longest_step = 1.0f / 60.0f;
constexpr float break_shake = 2.5f;

float random_between(std::minstd_rand& random, float low, float high)
{
    return std::uniform_real_distribution<float>{low, high}(random);
}

// Picks the pieces; one generator for all, so that no two plants break alike
struct DebrisRandom
{
    std::minstd_rand random{11};
};

std::minstd_rand& debris_random(World& world)
{
    if (world.try_resource<DebrisRandom>() == nullptr)
    {
        world.insert_resource(DebrisRandom{});
    }
    return world.resource<DebrisRandom>().random;
}

Vec2 center_of(const Rect& rect)
{
    return rect.position + rect.size * 0.5f;
}

// Whether the rectangle is within the reach of the hammer, measured from the point of the
// shaft that is closest to its center.
bool touches(const HammerReach& reach, const Rect& rect)
{
    const Vec2 along = reach.to - reach.from;
    const float length = ember::dot(along, along);
    const float part =
        length > 0.0f
            ? std::clamp(ember::dot(center_of(rect) - reach.from, along) / length, 0.0f, 1.0f)
            : 0.0f;
    const Vec2 point = reach.from + along * part;
    const Vec2 nearest{std::clamp(point.x, rect.position.x, rect.position.x + rect.size.x),
                       std::clamp(point.y, rect.position.y, rect.position.y + rect.size.y)};
    return (nearest - point).length() <= reach.radius;
}

// What a sprite covers; its transform is the center of its picture.
Rect covered_by(const Transform& transform, const ember::ecs::Sprite& sprite)
{
    const Vec2 size{sprite.source.size.x * solid_width, sprite.source.size.y};
    return {.position = transform.position - size * 0.5f, .size = size};
}

// Away from the hammer's owner and up, each piece a little differently.
Vec2 throw_velocity(std::minstd_rand& random, float direction, float strength)
{
    return Vec2{direction * random_between(random, 40.0f, 420.0f) +
                    random_between(random, -110.0f, 110.0f),
                -random_between(random, 180.0f, 620.0f)} *
           strength;
}

void throw_piece(World& world, Level& level, std::string_view picture, float radius, bool is_light,
                 Vec2 position, float direction)
{
    std::minstd_rand& random = debris_random(world);
    const Entity piece = world.create();
    world.add<ember::ecs::Name>(piece, {std::format("debris {}", picture)});
    world.add<Transform>(piece,
                         {.position = position, .rotation = random_between(random, -pi, pi)});
    world.add<ember::ecs::Sprite>(piece, {.layer = debris_layer});
    world.add<Animator>(piece, {.atlas = std::string{debris_atlas},
                                .animation = std::string{picture},
                                .is_facing_left = random() % 2 == 0});
    world.add<Debris>(piece, {.velocity = throw_velocity(random, direction, 1.0f),
                              .spin = random_between(random, -14.0f, 14.0f),
                              .radius = radius,
                              .is_light = is_light});
    level.entities.push_back(piece);
}

// A puff of flecks where the plant was hit.
void throw_flecks(World& world, Level& level, const Rect& area, float direction, bool is_glowing)
{
    const Entity puff = world.create();
    world.add<ember::ecs::Name>(puff, {"plant flecks"});
    world.add<Transform>(puff, {.position = center_of(area)});
    world.add<ember::ecs::Emitter>(
        puff,
        {.burst_count = 12 + static_cast<std::uint32_t>(area.size.y / 12.0f),
         .is_emitting = false,
         .lifetime = std::chrono::duration<float>{0.5f},
         .min_speed = 60.0f,
         .max_speed = 330.0f,
         .direction = direction > 0.0f ? -0.6f : -pi + 0.6f,
         .spread = 1.0f,
         .acceleration = {0.0f, 500.0f},
         .start_color =
             is_glowing ? ember::Color{235, 255, 190, 255} : ember::Color{140, 180, 80, 230},
         .end_color = is_glowing ? ember::Color{190, 230, 120, 0} : ember::Color{50, 80, 40, 0},
         .start_size = 5.0f,
         .end_size = 1.5f});
    level.entities.push_back(puff);
}

void break_plant(World& world, Level& level, Entity entity, float direction)
{
    Plant& plant = world.get<Plant>(entity);
    Animator& animator = world.get<Animator>(entity);
    const Rect area =
        covered_by(world.get<Transform>(entity), world.get<ember::ecs::Sprite>(entity));
    const auto known = std::ranges::find(pieces_of_plants, animator.animation, &Pieces::plant);
    const Pieces pieces = known != pieces_of_plants.end() ? *known : other_pieces;
    plant.is_cut = true;
    animator.play(animator.animation + std::string{cut_suffix});

    std::minstd_rand& random = debris_random(world);
    const auto throw_all =
        [&](int count, std::span<const std::string_view> pictures, float radius, bool is_light)
    {
        for (int i = 0; i < count; ++i)
        {
            // From the part above the stump
            const Vec2 position{area.position.x + area.size.x * random_between(random, 0.0f, 1.0f),
                                area.position.y +
                                    area.size.y * random_between(random, 0.05f, 0.7f)};
            throw_piece(world, level, pictures[random() % pictures.size()], radius, is_light,
                        position, direction);
        }
    };
    constexpr std::array<std::string_view, 3> stalks{"stalk_a", "stalk_b", "stalk_c"};
    constexpr std::array<std::string_view, 2> leaves{"leaf_a", "leaf_b"};
    constexpr std::array<std::string_view, 1> blades{"blade"};
    constexpr std::array<std::string_view, 1> buds{"bud"};
    throw_all(pieces.stalks, stalks, 9.0f, false);
    throw_all(pieces.leaves, leaves, 4.0f, true);
    throw_all(pieces.blades, blades, 3.0f, true);
    throw_all(pieces.buds, buds, 7.0f, false);
    throw_flecks(world, level, area, direction, pieces.buds > 0);
    if (pieces.stalks > 0)
    {
        shake_camera(world, break_shake);
    }
}

// The solid that a piece is in, or null.
const Block* solid_at(const LevelFile& data, Vec2 point, float radius)
{
    const auto found = std::ranges::find_if(data.solids,
                                            [point, radius](const Block& solid)
                                            {
                                                return point.x > solid.x - radius &&
                                                       point.x < solid.x + solid.width + radius &&
                                                       point.y > solid.y - radius &&
                                                       point.y < solid.y + solid.height + radius;
                                            });
    return found != data.solids.end() ? &*found : nullptr;
}

void land(Debris& debris, Transform& transform)
{
    debris.velocity.y = -debris.velocity.y * bounce;
    debris.velocity.x *= slide;
    debris.spin *= slide;
    if (debris.is_light || std::abs(debris.velocity.y) < rest_speed)
    {
        debris.is_resting = true;
        debris.velocity = {};
        transform.position.y += sink;
    }
}

void fly(const LevelFile& data, Debris& debris, Transform& transform, float dt)
{
    Vec2 velocity = debris.velocity;
    if (debris.is_light)
    {
        debris.velocity = debris.velocity * std::exp(-light_drag * dt);
        velocity.x += sway_speed * std::sin(debris.age * sway_rate + debris.spin);
    }
    debris.velocity.y += (debris.is_light ? light_gravity : gravity) * dt;
    transform.rotation += debris.spin * dt;

    // One axis at a time, to know which side of a solid was hit
    Vec2& position = transform.position;
    const float x = position.x + velocity.x * dt;
    if (solid_at(data, {x, position.y}, debris.radius) == nullptr)
    {
        position.x = x;
    }
    else
    {
        debris.velocity.x = -debris.velocity.x * bounce;
    }
    const float y = position.y + velocity.y * dt;
    const Block* solid = solid_at(data, {position.x, y}, debris.radius);
    if (solid == nullptr)
    {
        position.y = y;
    }
    else if (velocity.y > 0.0f)
    {
        // Not up to the top of a wall it has got into from the side
        if (position.y <= solid->y)
        {
            position.y = solid->y - debris.radius;
        }
        land(debris, transform);
    }
    else
    {
        debris.velocity.y = 0.0f;
    }
}

} // namespace

void break_plants(World& world)
{
    Level* level = world.try_resource<Level>();
    if (level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    const std::optional<HammerReach> reach = hammer_reach(world, level->player);
    if (!reach)
    {
        return;
    }
    const float owner_x = world.get<Transform>(level->player).position.x;
    const auto away = [owner_x](float x)
    {
        return x >= owner_x ? 1.0f : -1.0f;
    };

    for (auto [entity, debris, transform] : world.view<Debris, const Transform>())
    {
        if (debris.is_resting && touches(*reach, {.position = transform.position, .size = {}}))
        {
            std::minstd_rand& random = debris_random(world);
            debris.is_resting = false;
            debris.age = 0.0f;
            debris.velocity = throw_velocity(random, away(transform.position.x), 0.7f);
            debris.spin = random_between(random, -10.0f, 10.0f);
        }
    }

    // Breaking a plant creates entities, so the plants are found first
    std::vector<std::pair<Entity, float>> hit;
    for (auto [entity, plant, transform, sprite] :
         world.view<const Plant, const Transform, const ember::ecs::Sprite>())
    {
        if (!plant.is_cut && touches(*reach, covered_by(transform, sprite)))
        {
            hit.emplace_back(entity, away(transform.position.x));
        }
    }
    for (const auto& [entity, direction] : hit)
    {
        break_plant(world, *level, entity, direction);
    }
}

void move_debris(World& world)
{
    const Level* level = world.try_resource<Level>();
    if (level == nullptr)
    {
        return;
    }
    const float dt = world.resource<ember::core::Time>().delta.count();
    const int steps = std::clamp(static_cast<int>(std::ceil(dt / longest_step)), 1, 8);
    const float step = std::min(dt / static_cast<float>(steps), longest_step);
    for (auto [entity, debris, transform] : world.view<Debris, Transform>())
    {
        debris.age += dt;
        for (int i = 0; i < steps && !debris.is_resting; ++i)
        {
            fly(level->data, debris, transform, step);
        }
        if (debris.is_resting)
        {
            // It falls over onto its side, turning to the nearer one
            const float lying = std::round(transform.rotation / pi) * pi;
            transform.rotation += (lying - transform.rotation) * (1.0f - std::exp(-14.0f * dt));
        }
    }
}

} // namespace game
