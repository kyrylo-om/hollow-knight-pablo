module game.level;

import ember.assets;
import ember.common;
import ember.core;
import ember.ecs;
import ember.render;
import game.assets;
import game.hitboxes;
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

// Solids without a picture: dark stone with a rim of moss
constexpr Color stone{14, 24, 21, 255};
constexpr Color moss{78, 112, 60, 255};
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
/// How quickly a shake fades out, per second, and how fast it swings on each axis.
constexpr float shake_fade = 7.0f;
constexpr Vec2 shake_swing{71.0f, 93.0f};

/// How far below the ground the top of an open gate is; level with it, Pablo would catch on it.
constexpr float gate_cover = 10.0f;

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
    /// How far it shakes now, in world units.
    float shake = 0.0f;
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

// A gate starts open, below its place. Its picture is behind the ground that it sinks into.
void create_gate(World& world, Level& level, const Block& block)
{
    const Vec2 shut = center_of(block);
    const float depth = block.height + gate_cover;
    const Vec2 open = shut + Vec2{0.0f, depth};

    const Entity dust = world.create();
    world.add<ember::ecs::Name>(dust, {"gate dust"});
    world.add<Transform>(dust, {.position = {shut.x, block.y + block.height}});
    world.add<ember::ecs::Emitter>(dust, {.is_emitting = false,
                                          .lifetime = std::chrono::duration<float>{0.6f},
                                          .min_speed = 60.0f,
                                          .max_speed = 280.0f,
                                          .direction = -std::numbers::pi_v<float> / 2.0f,
                                          .spread = 1.1f,
                                          .acceleration = {0.0f, 500.0f},
                                          .start_color = {120, 160, 70, 230},
                                          .end_color = {40, 60, 35, 0},
                                          .start_size = 7.0f,
                                          .end_size = 2.0f});

    const Entity gate = world.create();
    world.add<ember::ecs::Name>(gate, {"gate"});
    world.add<Transform>(gate, {.position = open});
    world.add<ember::ecs::Velocity>(gate);
    world.add<ember::ecs::RigidBody>(gate, {.type = ember::ecs::BodyType::Kinematic,
                                            .friction = 0.0f});
    world.add<ember::ecs::Collider>(gate, {.shape = ember::ecs::ColliderShape::Box,
                                           .size = {block.width, block.height}});
    world.add<Interpolated>(gate, {.previous = open, .current = open});
    world.add<Gate>(gate, {.shut_y = shut.y, .depth = depth, .dust = dust});
    level.entities.append_range(std::array{dust, gate});

    if (!has_animation(world, platform_atlas, block.platform))
    {
        ember::core::log_error("{}: there is no gate {}; it is invisible", level.file,
                               block.platform);
        return;
    }
    const Entity sprite = create_platform_sprite(world, gate, block);
    world.get<ember::ecs::Sprite>(sprite).layer = level_layer - 1;
    level.entities.push_back(sprite);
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
    if (has_animation(world, decoration_atlas, decoration.name + std::string{cut_suffix}))
    {
        world.add<Plant>(sprite);
    }
    return sprite;
}

void create_backgrounds(World& world, Level& level)
{
    int order = 0;
    for (const BackgroundLayer& background : level.data.backgrounds)
    {
        const std::string file = std::format("backgrounds/{}.png", background.name);
        const auto texture = world.resource<ember::assets::AssetManager>().load_texture(file);
        if (!texture)
        {
            ember::core::log_error("{}: the background {} cannot be loaded", level.file, file);
            continue;
        }
        const Vec2 center = center_of(level.data.bounds);
        const int layer = background.depth < 1.0f ? ember::render::layer::background
                                                  : ember::render::layer::foreground;
        const Entity entity = world.create();
        world.add<ember::ecs::Name>(entity, {std::format("background {}", background.name)});
        world.add<Transform>(entity, {.position = center});
        world.add<ember::ecs::Sprite>(entity, {.texture = *texture, .layer = layer + order});
        world.add<ember::ecs::Parallax>(entity, {.depth = background.depth, .origin = center});
        level.entities.push_back(entity);
        ++order;
    }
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

// Replaces the room with the one in `data`. Pablo stays where he is.
void construct(World& world, Level& level, LevelFile data)
{
    level.data = std::move(data);
    level.camera_area = level.data.bounds;

    for (const Entity entity : level.entities)
    {
        world.destroy(entity);
    }
    level.entities.clear();
    create_backgrounds(world, level);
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
    for (const Block& gate : level.data.arena.gates)
    {
        create_gate(world, level, gate);
    }
    std::mt19937 random{1};
    for (int i = 0; i < level.data.wisp_count; ++i)
    {
        level.entities.push_back(create_wisp(world, random, level.data.bounds));
    }

    ember::core::log_info("built {}: {} solids", level.file, level.data.solids.size());
}

const Exit* find_exit(const LevelFile& data, std::string_view name)
{
    const auto found = std::ranges::find(data.exits, name, &Exit::name);
    return found != data.exits.end() ? &*found : nullptr;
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
    construct(world, level, *std::move(data));

    if (!world.is_alive(level.player))
    {
        level.player = spawn_player(world, {level.data.spawn_x, level.data.spawn_y});
    }
}

Exit enter_level(World& world, const Exit& exit)
{
    Level& level = world.resource<Level>();
    Exit entry = exit;
    if (std::optional<LevelFile> data = read_level(world, exit.level))
    {
        level.file = exit.level;
        ++level.visit;
        construct(world, level, *std::move(data));
        if (const Exit* found = find_exit(level.data, exit.entry))
        {
            entry = *found;
        }
        else
        {
            ember::core::log_error("{}: there is no exit {}; Pablo starts at the spawn",
                                   level.file, exit.entry);
            entry.x = entry.arrive_x = level.data.spawn_x;
            entry.y = entry.arrive_y = level.data.spawn_y;
            entry.width = entry.height = 0.0f;
        }
    }
    const Vec2 arrival{entry.arrive_x, entry.arrive_y};
    place_player(world, level.player, arrival);
    // Only the place where he appears is at the door; after dying he is back inside the room
    const float door = std::clamp(arrival.x, entry.x, entry.x + entry.width);
    const Vec2 shift{door - arrival.x, 0.0f};
    world.get<Transform>(level.player).position += shift;
    auto& drawn = world.get<Interpolated>(level.player);
    drawn.previous += shift;
    drawn.current += shift;

    CameraRig& rig = world.resource<CameraRig>();
    rig.is_placed = false;
    rig.look = door > arrival.x ? -look_ahead : look_ahead;
    return entry;
}

void shake_camera(World& world, float strength)
{
    CameraRig& rig = world.resource<CameraRig>();
    rig.shake = std::max(rig.shake, strength);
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
        show_hitbox(world,
                    {.position = {thorns.x, thorns.y}, .size = {thorns.width, thorns.height}},
                    Victim::Pablo, HitboxTime::Step);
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
    const float scale = world.resource<ScreenFit>().scale;
    const Vec2 half_view = world.resource<ScreenFit>().window * (0.5f / scale);
    const Block& area = level->camera_area;
    Vec2 target = drawn_position(world, level->player) + Vec2{rig->look, -look_up};
    // Kept inside before following, so that the camera glides when the area changes
    target.x = clamp_axis(target.x, area.x, area.x + area.width, half_view.x);
    target.y = clamp_axis(target.y, area.y, area.y + area.height, half_view.y);

    if (!rig->is_placed)
    {
        rig->position = target;
        rig->is_placed = true;
    }
    rig->position.x += (target.x - rig->position.x) * (1.0f - std::exp(-follow_rate_x * dt));
    rig->position.y += (target.y - rig->position.y) * (1.0f - std::exp(-follow_rate_y * dt));

    const Block& bounds = level->data.bounds;
    rig->position.x =
        clamp_axis(rig->position.x, bounds.x, bounds.x + bounds.width, half_view.x);
    rig->position.y =
        clamp_axis(rig->position.y, bounds.y, bounds.y + bounds.height, half_view.y);

    rig->shake *= std::exp(-shake_fade * dt);
    const auto time = static_cast<float>(world.resource<ember::core::Time>().elapsed.count());
    const Vec2 shake = Vec2{std::sin(time * shake_swing.x), std::sin(time * shake_swing.y)} *
                       rig->shake;

    // Drawn from whole pixels, like the sprites, so the art does not shimmer
    auto& camera = world.get<ember::ecs::Camera>(rig->camera);
    camera.position = snap_to_pixels(rig->position + shake, scale);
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
