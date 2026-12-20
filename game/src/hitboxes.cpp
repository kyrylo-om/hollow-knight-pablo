module game.hitboxes;

import ember.common;
import ember.core;
import ember.debug;
import ember.ecs;
import ember.platform;
import ember.render;
import game.screen;
import std;

namespace game
{

namespace
{

using ember::Color;
using ember::Rect;
using ember::Vec2;
using ember::ecs::World;

constexpr Color pablo_color{255, 64, 64, 255};
constexpr Color enemies_color{64, 168, 255, 255};
/// Alpha of the fill inside a rectangle.
constexpr std::uint8_t fill_alpha = 48;
/// Thickness of the outlines on the screen, in pixels.
constexpr float outline_pixels = 2.0f;
/// A ray ends in a small ring of this radius on the screen, so that a short one shows.
constexpr float ray_end_pixels = 4.0f;
constexpr float flash_time = 0.2f;

struct Capsule
{
    Vec2 from{};
    Vec2 to{};
    float radius = 0.0f;
};

struct Shown
{
    std::variant<Rect, Capsule> shape{};
    Victim victim = Victim::Pablo;
    HitboxTime time = HitboxTime::Step;
    /// `Time::elapsed` at which a flash is over.
    double until = 0.0;
};

struct Hitboxes
{
    std::vector<Shown> shown;
};

void remember(World& world, std::variant<Rect, Capsule> shape, Victim victim, HitboxTime time)
{
    // Only the debug systems create the list
    Hitboxes* hitboxes = world.try_resource<Hitboxes>();
    if (hitboxes == nullptr)
    {
        return;
    }
    const double now = world.resource<ember::core::Time>().elapsed.count();
    hitboxes->shown.push_back(
        {.shape = shape, .victim = victim, .time = time, .until = now + flash_time});
}

void forget(World& world, HitboxTime time)
{
    if (world.try_resource<Hitboxes>() == nullptr)
    {
        world.insert_resource(Hitboxes{});
    }
    const double now = world.resource<ember::core::Time>().elapsed.count();
    std::erase_if(
        world.resource<Hitboxes>().shown, [time, now](const Shown& shown)
        { return shown.time == time || (shown.time == HitboxTime::Flash && shown.until <= now); });
}

void draw_rect(ember::platform::Graphics& graphics, const Rect& rect, Color color, float thickness)
{
    graphics.draw_rect(rect, {color.r, color.g, color.b, fill_alpha});
    graphics.draw_rect_outline(rect, thickness, color);
}

// The two ends as rings and the lines along both sides, which together outline everything the
// circle covers on its way from one end to the other
void draw_capsule(ember::platform::Graphics& graphics, const Capsule& capsule, Color color,
                  float thickness)
{
    const Vec2 along = capsule.to - capsule.from;
    const float length = along.length();
    if (capsule.radius <= 0.0f)
    {
        graphics.draw_line(capsule.from, capsule.to, thickness, color);
        graphics.draw_circle_outline(capsule.to, ray_end_pixels * thickness / outline_pixels,
                                     color);
        return;
    }
    graphics.draw_circle_outline(capsule.from, capsule.radius, color);
    if (length <= 0.0f)
    {
        return;
    }
    graphics.draw_circle_outline(capsule.to, capsule.radius, color);
    const Vec2 side = Vec2{-along.y, along.x} * (capsule.radius / length);
    graphics.draw_line(capsule.from + side, capsule.to + side, thickness, color);
    graphics.draw_line(capsule.from - side, capsule.to - side, thickness, color);
}

} // namespace

void show_hitbox(World& world, const Rect& rect, Victim victim, HitboxTime time)
{
    remember(world, rect, victim, time);
}

void show_hitbox(World& world, Vec2 from, Vec2 to, float radius, Victim victim, HitboxTime time)
{
    remember(world, Capsule{.from = from, .to = to, .radius = radius}, victim, time);
}

void forget_step_hitboxes(World& world)
{
    forget(world, HitboxTime::Step);
}

void forget_frame_hitboxes(World& world)
{
    forget(world, HitboxTime::Frame);
}

void draw_hitboxes(World& world)
{
    const auto* overlay = world.try_resource<ember::debug::DebugOverlay>();
    const Hitboxes* hitboxes = world.try_resource<Hitboxes>();
    const ScreenFit* fit = world.try_resource<ScreenFit>();
    const auto* active = world.try_resource<ember::render::ActiveCamera>();
    if (overlay == nullptr || !overlay->is_visible() || !overlay->are_colliders_outlined() ||
        hitboxes == nullptr || fit == nullptr || active == nullptr)
    {
        return;
    }
    const auto* camera = world.try_get<ember::ecs::Camera>(active->entity);
    if (camera == nullptr)
    {
        return;
    }
    auto& graphics = world.resource<ember::platform::Graphics>();
    graphics.begin_view(
        {.target = camera->position, .offset = fit->window / 2.0f, .zoom = camera->zoom});
    // Thin on the screen however far the camera zooms in
    const float thickness = outline_pixels / camera->zoom;
    for (const Shown& shown : hitboxes->shown)
    {
        const Color color = shown.victim == Victim::Pablo ? pablo_color : enemies_color;
        if (const Rect* rect = std::get_if<Rect>(&shown.shape))
        {
            draw_rect(graphics, *rect, color, thickness);
        }
        else
        {
            draw_capsule(graphics, std::get<Capsule>(shown.shape), color, thickness);
        }
    }
    graphics.end_view();
}

} // namespace game
