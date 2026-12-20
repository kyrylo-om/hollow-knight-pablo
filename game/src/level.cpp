module game.level;

import ember.assets;
import ember.common;
import ember.core;
import ember.ecs;
import ember.render;
import game.assets;
import game.player;
import game.screen;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Rect;
using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::World;
using ember::render::LineShape;
using ember::render::RectShape;
using ember::render::ShapeQueue;

// Placeholder look of the room: dark stone with a rim of moss, in a green haze
constexpr Color stone{14, 24, 21, 255};
constexpr Color moss{78, 112, 60, 255};
constexpr Color far_pillar{36, 64, 54, 255};
constexpr Color near_pillar{24, 43, 36, 255};
constexpr float moss_thickness = 5.0f;
constexpr Color thorn{176, 84, 98, 255};
/// Width of one thorn at its base.
constexpr float thorn_width = 16.0f;

constexpr int level_layer = ember::render::layer::world - 10;
constexpr std::string_view platform_atlas = "platforms";
constexpr std::string_view decoration_atlas = "overlays";

/// How far ahead of Pablo the camera looks, and how much above his center.
constexpr float look_ahead = 90.0f;
constexpr float look_up = 40.0f;
/// How quickly the camera catches up, per second; higher is tighter.
constexpr float follow_rate_x = 5.0f;
constexpr float follow_rate_y = 3.5f;
constexpr float look_ahead_rate = 2.5f;

/// A glowing spore that wanders around a point, trailing particles.
struct Wisp
{
    Vec2 origin{};
    Vec2 reach{};
    float speed = 0.0f;
    float phase = 0.0f;
};

/// Where the camera is, before rounding to whole pixels for drawing.
struct CameraRig
{
    Entity camera{};
    Vec2 position{};
    float look = 0.0f;
    bool is_placed = false;
};

/// A background pillar: x in the world, width, and depth 0 (far) to 1 (at the level).
struct Pillar
{
    float x = 0.0f;
    float width = 0.0f;
    float depth = 0.0f;
};

Rect to_rect(const Block& block)
{
    return {.position = {block.x, block.y}, .size = {block.width, block.height}};
}

Vec2 center_of(const Block& block)
{
    return {block.x + block.width / 2.0f, block.y + block.height / 2.0f};
}

std::optional<LevelFile> read_level(const World& world, std::string_view file)
{
    const std::optional<std::string_view> text =
        world.resource<ember::assets::AssetCatalog>().find_text(file);
    if (!text)
    {
        ember::core::log_error("there is no level {}", file);
        return std::nullopt;
    }
    std::expected<LevelFile, ember::JsonError> level = ember::Json::parse(*text).and_then(
        [](const ember::Json& json) { return ember::from_json<LevelFile>(json); });
    if (!level)
    {
        ember::core::log_error("{}: {}: {}", file, level.error().path, level.error().message);
        return std::nullopt;
    }
    return *std::move(level);
}

Entity create_wisp(World& world, std::mt19937& random, const Block& bounds)
{
    std::uniform_real_distribution<float> unit{0.0f, 1.0f};
    const Vec2 origin{bounds.x + bounds.width * unit(random),
                      bounds.y + bounds.height * (0.15f + 0.7f * unit(random))};
    const Entity wisp = world.create();
    world.add<ember::ecs::Name>(wisp, {"wisp"});
    world.add<Transform>(wisp, {.position = origin});
    world.add<Wisp>(wisp, {.origin = origin,
                           .reach = {60.0f + 140.0f * unit(random), 30.0f + 60.0f * unit(random)},
                           .speed = 0.15f + 0.25f * unit(random),
                           .phase = 6.28f * unit(random)});
    world.add<ember::ecs::Emitter>(wisp, {.emission_rate = 5.0f,
                                          .lifetime = std::chrono::duration<float>{3.0f},
                                          .min_speed = 3.0f,
                                          .max_speed = 12.0f,
                                          .direction = -std::numbers::pi_v<float> / 2.0f,
                                          .spread = std::numbers::pi_v<float>,
                                          .acceleration = {0.0f, -5.0f},
                                          .start_color = {200, 255, 180, 170},
                                          .end_color = {110, 190, 120, 0},
                                          .start_size = 3.5f,
                                          .end_size = 0.5f});
    return wisp;
}

bool has_animation(const World& world, std::string_view atlas_name, std::string_view name)
{
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    const SpriteAtlas* atlas = atlases == nullptr ? nullptr : atlases->find(atlas_name);
    return atlas != nullptr && atlas->find_animation(name) != nullptr;
}

Entity create_platform_sprite(World& world, Entity solid, const Block& block)
{
    const Entity sprite = world.create();
    world.add<Transform>(sprite, {.position = center_of(block)});
    world.add<ember::ecs::Sprite>(sprite, {.layer = level_layer});
    world.add<Animator>(sprite, {.atlas = std::string{platform_atlas},
                                 .animation = block.platform});
    world.add<SpriteAnchor>(sprite, {.body = solid,
                                     .offset = {-block.width / 2.0f, -block.height / 2.0f}});
    world.add<ember::ecs::Name>(sprite, {std::format("platform sprite {}", block.platform)});
    return sprite;
}

int layer_of(DecorationDepth depth)
{
    switch (depth)
    {
        case DecorationDepth::Behind:
            return level_layer - 1;
        case DecorationDepth::OnPlatform:
            return level_layer + 1;
        case DecorationDepth::InFront:
            return ember::render::layer::world + 1;
    }
    std::unreachable();
}

// The origin is an entity at (0, 0), so that the offset of the anchor is a point of the level.
Entity create_decoration(World& world, Entity origin, const Decoration& decoration)
{
    const Vec2 point{decoration.x, decoration.y};
    const Entity sprite = world.create();
    world.add<Transform>(sprite, {.position = point});
    world.add<ember::ecs::Sprite>(sprite, {.layer = layer_of(decoration.depth)});
    world.add<Animator>(sprite, {.atlas = std::string{decoration_atlas},
                                 .animation = decoration.name,
                                 .is_facing_left = decoration.is_flipped});
    world.add<SpriteAnchor>(sprite, {.body = origin, .offset = point});
    world.add<ember::ecs::Name>(sprite, {std::format("decoration {}", decoration.name)});
    return sprite;
}

// Pillars behind the room at two depths. They come from a fixed seed, so the background is
// the same every time.
std::vector<Pillar> make_pillars(const Block& bounds)
{
    std::mt19937 random{7};
    std::uniform_real_distribution<float> unit{0.0f, 1.0f};
    std::vector<Pillar> pillars;
    for (const float depth : {0.35f, 0.6f})
    {
        for (float x = bounds.x; x < bounds.x + bounds.width; x += 260.0f + 200.0f * unit(random))
        {
            pillars.push_back({.x = x, .width = std::round(40.0f + 70.0f * unit(random) * depth),
                               .depth = depth});
        }
    }
    return pillars;
}

// Keeps the camera inside the level, or centered on it if the level is smaller than the
// screen.
float clamp_axis(float value, float low, float high, float half_view)
{
    if (high - low <= 2.0f * half_view)
    {
        return (low + high) / 2.0f;
    }
    return std::clamp(value, low + half_view, high - half_view);
}

} // namespace

void create_camera(World& world)
{
    const Entity camera = world.create();
    world.add<ember::ecs::Camera>(camera);
    world.add<ember::ecs::Name>(camera, {"camera"});
    world.resource<ember::render::ActiveCamera>().entity = camera;
    world.insert_resource(CameraRig{.camera = camera});
}

void build_level(World& world)
{
    if (world.try_resource<Level>() == nullptr)
    {
        world.insert_resource(Level{});
    }
    Level& level = world.resource<Level>();
    const int version = world.resource<AssetVersion>().value;
    if (level.version == version)
    {
        return;
    }
    level.version = version;
    std::optional<LevelFile> data = read_level(world, level.file);
    if (!data)
    {
        return;  // a broken file keeps the room as it was
    }
    level.data = *std::move(data);

    for (const Entity entity : level.entities)
    {
        world.destroy(entity);
    }
    level.entities.clear();
    for (Block& block : level.data.solids)
    {
        const Entity solid = world.create();
        world.add<Transform>(solid, {.position = center_of(block)});
        world.add<ember::ecs::RigidBody>(solid, {.type = ember::ecs::BodyType::Static});
        world.add<ember::ecs::Collider>(solid, {.shape = ember::ecs::ColliderShape::Box,
                                                .size = {block.width, block.height}});
        world.add<ember::ecs::Name>(solid, {block.platform.empty()
                                                ? "stone"
                                                : std::format("platform {}", block.platform)});
        level.entities.push_back(solid);
        if (block.platform.empty())
        {
            continue;
        }
        if (!has_animation(world, platform_atlas, block.platform))
        {
            ember::core::log_error("{}: there is no platform {}; it is drawn as stone", level.file,
                                   block.platform);
            block.platform.clear();
            continue;
        }
        level.entities.push_back(create_platform_sprite(world, solid, block));
    }
    const Entity origin = world.create();
    world.add<Transform>(origin);
    world.add<ember::ecs::Name>(origin, {"decoration origin"});
    level.entities.push_back(origin);
    for (const Decoration& decoration : level.data.decorations)
    {
        if (!has_animation(world, decoration_atlas, decoration.name))
        {
            ember::core::log_error("{}: there is no decoration {}", level.file, decoration.name);
            continue;
        }
        level.entities.push_back(create_decoration(world, origin, decoration));
    }
    std::mt19937 random{1};
    for (int i = 0; i < level.data.wisp_count; ++i)
    {
        level.entities.push_back(create_wisp(world, random, level.data.bounds));
    }

    if (!world.is_alive(level.player))
    {
        level.player = spawn_player(world, {level.data.spawn_x, level.data.spawn_y});
    }
    ember::core::log_info("built {}: {} solids", level.file, level.data.solids.size());
}

void touch_thorns(World& world)
{
    const Level* level = world.try_resource<Level>();
    if (level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    const Vec2 center = world.get<Transform>(level->player).position;
    // His spin reaches past his body all around, so it touches the thorns before he can, and
    // they throw him up instead of hurting him
    if (is_spinning(world.get<Player>(level->player)))
    {
        for (const Block& thorns : level->data.thorns)
        {
            const Vec2 nearest{std::clamp(center.x, thorns.x, thorns.x + thorns.width),
                               std::clamp(center.y, thorns.y, thorns.y + thorns.height)};
            const Vec2 away = center - nearest;
            const float distance = away.length();
            if (distance <= spin_radius)
            {
                // Inside them there is no nearest side; they are on the ground, so up
                const Vec2 normal = distance > 0.0f ? away / distance : Vec2{0.0f, -1.0f};
                bounce_off(world, level->player, {}, nearest, normal);
                return;
            }
        }
        return;
    }
    for (const Block& thorns : level->data.thorns)
    {
        const Vec2 middle = center_of(thorns);
        if (std::abs(center.x - middle.x) < (player_size.x + thorns.width) / 2.0f &&
            std::abs(center.y - middle.y) < (player_size.y + thorns.height) / 2.0f)
        {
            hurt_player(world, level->player, middle);
            return;
        }
    }
}

void drift_wisps(World& world)
{
    const auto time = static_cast<float>(world.resource<ember::core::Time>().elapsed.count());
    for (auto [entity, wisp, transform] : world.view<const Wisp, Transform>())
    {
        const float angle = time * wisp.speed + wisp.phase;
        transform.position = wisp.origin + Vec2{std::cos(angle) * wisp.reach.x,
                                                std::sin(angle * 1.7f) * wisp.reach.y};
    }
}

void follow_player(World& world)
{
    CameraRig* rig = world.try_resource<CameraRig>();
    const Level* level = world.try_resource<Level>();
    if (rig == nullptr || level == nullptr || !world.is_alive(level->player))
    {
        return;
    }
    const float dt = world.resource<ember::core::Time>().delta.count();
    const Player& player = world.get<Player>(level->player);

    // Looking ahead turns around smoothly when he does
    const float wanted_look = player.is_facing_left ? -look_ahead : look_ahead;
    rig->look += (wanted_look - rig->look) * (1.0f - std::exp(-look_ahead_rate * dt));
    const Vec2 target = drawn_position(world, level->player) + Vec2{rig->look, -look_up};

    if (!rig->is_placed)
    {
        rig->position = target;
        rig->is_placed = true;
    }
    rig->position.x += (target.x - rig->position.x) * (1.0f - std::exp(-follow_rate_x * dt));
    rig->position.y += (target.y - rig->position.y) * (1.0f - std::exp(-follow_rate_y * dt));

    // A larger window shows the same part of the world, scaled up
    const float scale = world.resource<ScreenFit>().scale;
    const Vec2 half_view = world.resource<ScreenFit>().window * (0.5f / scale);
    const Block& bounds = level->data.bounds;
    rig->position.x =
        clamp_axis(rig->position.x, bounds.x, bounds.x + bounds.width, half_view.x);
    rig->position.y =
        clamp_axis(rig->position.y, bounds.y, bounds.y + bounds.height, half_view.y);

    // Drawn from whole pixels, like the sprites, so the art does not shimmer
    auto& camera = world.get<ember::ecs::Camera>(rig->camera);
    camera.position = snap_to_pixels(rig->position, scale);
    camera.zoom = scale;
}

void draw_level(World& world)
{
    const Level* level = world.try_resource<Level>();
    if (level == nullptr)
    {
        return;
    }
    ShapeQueue& shapes = world.resource<ShapeQueue>();
    const Block& bounds = level->data.bounds;

    // Made again every frame from the bounds, a few dozen numbers, so a reloaded level with
    // other bounds gets a fitting background
    for (const Pillar& pillar : make_pillars(bounds))
    {
        const Vec2 corner{pillar.x, bounds.y - 400.0f};
        shapes.add({.geometry = RectShape{.rect = {corner, {pillar.width, bounds.height + 800.0f}}},
                    .color = pillar.depth < 0.5f ? far_pillar : near_pillar,
                    .layer = ember::render::layer::background +
                             static_cast<int>(pillar.depth * 10.0f),
                    .parallax = {.depth = pillar.depth, .origin = corner}});
    }

    for (const Block& block : level->data.thorns)
    {
        const int count = std::max(1, static_cast<int>(block.width / thorn_width));
        const float width = block.width / static_cast<float>(count);
        const float bottom = block.y + block.height;
        for (int i = 0; i < count; ++i)
        {
            const float left = block.x + width * static_cast<float>(i);
            // Every other thorn is lower, and they lean to both sides
            const bool is_low = i % 2 == 1;
            const Vec2 tip{left + width * (is_low ? 0.75f : 0.35f),
                           block.y + (is_low ? block.height * 0.3f : 0.0f)};
            for (const float base : {0.2f, 0.5f, 0.8f})
            {
                shapes.add({.geometry = LineShape{.from = {left + width * base, bottom},
                                                  .to = tip, .thickness = 3.0f},
                            .color = thorn,
                            .layer = level_layer});
            }
        }
    }

    for (const Block& block : level->data.solids)
    {
        if (!block.platform.empty())
        {
            continue;  // has a sprite
        }
        shapes.add({.geometry = RectShape{.rect = to_rect(block)}, .color = stone,
                    .layer = level_layer});
        shapes.add({.geometry = RectShape{.rect = {{block.x, block.y},
                                                   {block.width, std::min(moss_thickness, block.height)}}},
                    .color = moss,
                    .layer = level_layer});
    }
}

} // namespace game
