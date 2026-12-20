module game.screen;

import ember.common;
import ember.ecs;
import ember.platform;
import game.sprites;
import std;

namespace game
{

void fit_screen(ember::ecs::World& world)
{
    if (world.try_resource<ScreenFit>() == nullptr)
    {
        world.insert_resource(ScreenFit{});
    }
    ScreenFit& fit = world.resource<ScreenFit>();
    fit.window = world.resource<ember::platform::Window>().size();
    // The smaller factor keeps the whole page visible on screens of any aspect ratio, the larger
    // one fills the window with a part of it
    const auto smaller = [&fit](ember::Vec2 size)
    {
        return std::min(fit.window.x / size.x, fit.window.y / size.y);
    };
    const auto larger = [&fit](ember::Vec2 size)
    {
        return std::max(fit.window.x / size.x, fit.window.y / size.y);
    };
    fit.scale = std::max({smaller(view_size), larger(largest_view), 0.1f});
    fit.menu_scale = std::max(smaller(menu_size), 0.1f);
}

ember::Vec2 snap_to_pixels(ember::Vec2 point, float scale)
{
    return {std::round(point.x * scale) / scale, std::round(point.y * scale) / scale};
}

ember::Vec2 page_origin(const ScreenFit& fit)
{
    return (fit.window - menu_size * fit.menu_scale) * 0.5f;
}

void draw_on_page(ember::ecs::World& world, const PageSprite& sprite)
{
    const auto* atlases = world.try_resource<SpriteAtlases>();
    const SpriteAtlas* atlas = atlases == nullptr ? nullptr : atlases->find(sprite.atlas);
    const AtlasAnimation* animation =
        atlas == nullptr ? nullptr : atlas->find_animation(sprite.animation);
    if (animation == nullptr || animation->frames.empty())
    {
        return;
    }

    const double length = std::ranges::fold_left(animation->durations, 0.0, std::plus{});
    double time = std::max(sprite.time, 0.0);
    if (animation->is_looping && length > 0.0)
    {
        time = std::fmod(time, length);
    }
    int index = animation->frames.back();
    for (std::size_t i = 0; i < animation->frames.size(); ++i)
    {
        if (time < animation->durations[i])
        {
            index = animation->frames[i];
            break;
        }
        time -= animation->durations[i];
    }

    const AtlasFrame& frame = atlas->file.frames[static_cast<std::size_t>(index)];
    const ScreenFit& fit = world.resource<ScreenFit>();
    const float scale = sprite.scale * fit.menu_scale;
    // The texture is drawn around its center; the pivot is placed instead, and a mirrored
    // frame has its pivot mirrored too
    float from_pivot_x = frame.width / 2.0f - frame.pivot_x;
    if (sprite.is_flipped_x)
    {
        from_pivot_x = -from_pivot_x;
    }
    const ember::Vec2 center =
        sprite.position +
        ember::Vec2{from_pivot_x, frame.height / 2.0f - frame.pivot_y} * sprite.scale;
    world.resource<ember::platform::Graphics>().draw_texture(
        atlas->texture,
        {.source = {.position = {frame.x, frame.y}, .size = {frame.width, frame.height}},
         .position = page_origin(fit) + center * fit.menu_scale,
         .scale = {scale, scale},
         .tint = sprite.tint,
         .is_flipped_x = sprite.is_flipped_x});
}

} // namespace game
