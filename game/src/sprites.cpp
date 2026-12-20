module game.sprites;

import ember.assets;
import ember.common;
import ember.core;
import ember.ecs;
import game.assets;
import game.screen;
import std;

namespace game
{
namespace
{

using ember::Vec2;
using ember::ecs::Sprite;
using ember::ecs::Transform;
using ember::ecs::World;

constexpr std::string_view atlas_folder = "sprites/";
constexpr std::string_view atlas_extension = ".json";

// Finds mistakes the packer would not make but a hand-edited file might, so that drawing
// never reads outside the frame list.
std::optional<std::string> check_atlas(const AtlasFile& file)
{
    const auto frame_count = static_cast<int>(file.frames.size());
    for (const AtlasAnimation& animation : file.animations)
    {
        if (animation.frames.empty() || animation.frames.size() != animation.durations.size())
        {
            return std::format("animation {} needs as many durations as frames, at least one",
                               animation.name);
        }
        for (const int frame : animation.frames)
        {
            if (frame < 0 || frame >= frame_count)
            {
                return std::format("animation {} uses frame {}, but there are {} frames",
                                   animation.name, frame, frame_count);
            }
        }
    }
    return std::nullopt;
}

std::optional<SpriteAtlas> load_atlas(World& world, std::string_view file_name)
{
    const std::optional<std::string_view> text =
        world.resource<ember::assets::AssetCatalog>().find_text(file_name);
    if (!text)
    {
        return std::nullopt;
    }
    std::expected<AtlasFile, ember::JsonError> file = ember::Json::parse(*text).and_then(
        [](const ember::Json& json) { return ember::from_json<AtlasFile>(json); });
    if (!file)
    {
        ember::core::log_error("{}: {}: {}", file_name, file.error().path, file.error().message);
        return std::nullopt;
    }
    if (const std::optional<std::string> problem = check_atlas(*file))
    {
        ember::core::log_error("{}: {}", file_name, *problem);
        return std::nullopt;
    }
    const auto texture =
        world.resource<ember::assets::AssetManager>().load_texture(file->texture);
    if (!texture)
    {
        ember::core::log_error("{}: the texture {} cannot be loaded", file_name, file->texture);
        return std::nullopt;
    }

    std::string_view name = file_name;
    name.remove_prefix(atlas_folder.size());
    name.remove_suffix(atlas_extension.size());
    return SpriteAtlas{.name = std::string{name}, .file = *std::move(file), .texture = *texture};
}

// The frame of the animation at the animator's time. Marks an animation that does not loop
// as finished once its time is past the end.
int current_frame(const AtlasAnimation& animation, Animator& animator)
{
    const float length = std::ranges::fold_left(animation.durations, 0.0f, std::plus{});
    if (length <= 0.0f)
    {
        return animation.frames.front();
    }
    float time = animator.time;
    if (animator.progress >= 0.0f)
    {
        time = std::min(animator.progress, 1.0f) * length;
    }
    else if (animation.is_looping)
    {
        time = std::fmod(time, length);
    }
    else if (time >= length)
    {
        animator.is_finished = true;
        return animation.frames.back();
    }
    for (std::size_t i = 0; i < animation.frames.size(); ++i)
    {
        if (time < animation.durations[i])
        {
            return animation.frames[i];
        }
        time -= animation.durations[i];
    }
    return animation.frames.back();
}

} // namespace

const AtlasAnimation* SpriteAtlas::find_animation(std::string_view animation) const
{
    const auto found = std::ranges::find(file.animations, animation, &AtlasAnimation::name);
    return found == file.animations.end() ? nullptr : &*found;
}

const SpriteAtlas* SpriteAtlases::find(std::string_view name) const
{
    const auto found = std::ranges::find(atlases, name, &SpriteAtlas::name);
    return found == atlases.end() ? nullptr : &*found;
}

void Animator::play(std::string_view name)
{
    if (animation != name)
    {
        restart(name);
    }
}

void Animator::restart(std::string_view name)
{
    animation = name;
    time = 0.0f;
    progress = -1.0f;
    is_finished = false;
}

Vec2 drawn_position(const World& world, ember::ecs::Entity entity)
{
    if (const Interpolated* positions = world.try_get<Interpolated>(entity); positions != nullptr)
    {
        const float alpha = world.resource<ember::core::Time>().fixed_alpha;
        return positions->previous + (positions->current - positions->previous) * alpha;
    }
    return world.get<Transform>(entity).position;
}

void load_sprite_atlases(World& world)
{
    if (world.try_resource<SpriteAtlases>() == nullptr)
    {
        world.insert_resource(SpriteAtlases{});
    }
    SpriteAtlases& atlases = world.resource<SpriteAtlases>();
    const int version = world.resource<AssetVersion>().value;
    if (atlases.version == version)
    {
        return;
    }
    atlases.version = version;
    atlases.atlases.clear();
    for (const std::string_view name :
         world.resource<AssetNames>().matching(atlas_folder, atlas_extension))
    {
        if (std::optional<SpriteAtlas> atlas = load_atlas(world, name))
        {
            atlases.atlases.push_back(*std::move(atlas));
        }
    }
}

void record_body_positions(World& world)
{
    for (auto [entity, positions, transform] : world.view<Interpolated, const Transform>())
    {
        positions.previous = positions.current;
        positions.current = transform.position;
    }
}

void animate_sprites(World& world)
{
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    if (atlases == nullptr)
    {
        return;
    }
    const float delta = world.resource<ember::core::Time>().delta.count();
    for (auto [entity, animator, sprite] : world.view<Animator, Sprite>())
    {
        const SpriteAtlas* atlas = atlases->find(animator.atlas);
        const AtlasAnimation* animation =
            atlas == nullptr ? nullptr : atlas->find_animation(animator.animation);
        if (animation == nullptr)
        {
            // A missing sheet or animation draws nothing rather than a wrong picture
            sprite.texture = {};
            animator.frame = -1;
            continue;
        }
        animator.time += delta * animator.speed;
        animator.frame = current_frame(*animation, animator);
        const AtlasFrame& frame = atlas->file.frames[static_cast<std::size_t>(animator.frame)];
        sprite.texture = atlas->texture;
        sprite.source = {.position = {frame.x, frame.y}, .size = {frame.width, frame.height}};
        sprite.is_flipped_x = animator.is_facing_left;
    }
}

void place_anchored_sprites(World& world)
{
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    if (atlases == nullptr)
    {
        return;
    }
    const ScreenFit* fit = world.try_resource<ScreenFit>();
    const float scale = fit != nullptr ? fit->scale : 1.0f;
    for (auto [entity, anchor, animator, transform] :
         world.view<const SpriteAnchor, const Animator, Transform>())
    {
        const SpriteAtlas* atlas = atlases->find(animator.atlas);
        if (atlas == nullptr || animator.frame < 0 || !world.is_alive(anchor.body))
        {
            continue;
        }
        const AtlasFrame& frame = atlas->file.frames[static_cast<std::size_t>(animator.frame)];
        const Vec2 point = drawn_position(world, anchor.body) + anchor.offset;
        // A mirrored frame has its pivot mirrored too
        const float pivot_x = animator.is_facing_left ? frame.width - frame.pivot_x : frame.pivot_x;
        // The top-left corner goes on a whole pixel of the screen, so the art stays sharp.
        // The camera is on whole pixels as well (see follow_player).
        const Vec2 top_left = snap_to_pixels({point.x - pivot_x, point.y - frame.pivot_y}, scale);
        transform.position = top_left + Vec2{frame.width, frame.height} * 0.5f;
    }
}

} // namespace game
