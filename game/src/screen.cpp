module game.screen;

import ember.common;
import ember.ecs;
import ember.platform;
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
    // The smaller factor keeps the whole view visible on screens of any aspect ratio
    fit.scale = std::max(std::min(fit.window.x / view_size.x, fit.window.y / view_size.y), 0.1f);
}

ember::Vec2 snap_to_pixels(ember::Vec2 point, float scale)
{
    return {std::round(point.x * scale) / scale, std::round(point.y * scale) / scale};
}

} // namespace game
