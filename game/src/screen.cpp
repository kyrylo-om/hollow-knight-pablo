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
    // The smaller factor keeps the whole page visible on screens of any aspect ratio, the larger
    // one fills the window with a part of it
    const auto smaller = [&fit](ember::Vec2 size)
    { return std::min(fit.window.x / size.x, fit.window.y / size.y); };
    const auto larger = [&fit](ember::Vec2 size)
    { return std::max(fit.window.x / size.x, fit.window.y / size.y); };
    fit.scale = std::max({smaller(view_size), larger(largest_view), 0.1f});
    fit.menu_scale = std::max(smaller(menu_size), 0.1f);
}

ember::Vec2 snap_to_pixels(ember::Vec2 point, float scale)
{
    return {std::round(point.x * scale) / scale, std::round(point.y * scale) / scale};
}

} // namespace game
