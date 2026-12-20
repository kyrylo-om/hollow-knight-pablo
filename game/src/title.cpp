module game.title;

import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import game.menu;
import game.screen;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Vec2;
using ember::ecs::World;

constexpr float pi = std::numbers::pi_v<float>;

// The figure in the mist, between the bamboo on the right: where its feet are, how large it
// is and how dark. It faces the middle of the screen, so its frames are mirrored.
constexpr Vec2 lurker_feet{1190.0f, 560.0f};
constexpr float lurker_scale = 0.42f;
constexpr Color lurker_tint{6, 20, 20, 170};
// Its eye in a frame of "petrovych", from the pivot; mirrored like the frame
constexpr Vec2 lurker_eye{-16.0f, -173.0f};
// The eye glints for `glint_length` seconds once every `glint_period`
constexpr float glint_period = 11.0f;
constexpr float glint_start = 7.5f;
constexpr float glint_length = 1.4f;
constexpr Color glint_color{255, 70, 48, 255};

// A cloud of mist drifting across the page from left to right, wrapping around
struct MistBank
{
    float y = 0.0f;
    float scale = 1.0f;
    float speed = 0.0f;
    float offset = 0.0f;
    float alpha = 0.0f;
};

// Far banks drift through the grove and around the figure; near ones over the floor
constexpr std::array far_mist{
    MistBank{.y = 540.0f, .scale = 2.0f, .speed = 9.0f, .offset = 0.0f, .alpha = 0.2f},
    MistBank{.y = 500.0f, .scale = 1.6f, .speed = 6.0f, .offset = 900.0f, .alpha = 0.16f},
    MistBank{.y = 590.0f, .scale = 2.4f, .speed = 12.0f, .offset = 1500.0f, .alpha = 0.2f},
};
constexpr std::array near_mist{
    MistBank{.y = 670.0f, .scale = 2.2f, .speed = 16.0f, .offset = 300.0f, .alpha = 0.22f},
    MistBank{.y = 700.0f, .scale = 2.6f, .speed = 11.0f, .offset = 1400.0f, .alpha = 0.2f},
};
// How far beyond the page a bank goes before it comes back on the other side
constexpr float mist_margin = 700.0f;

constexpr int spore_count = 42;
constexpr Color spore_color{204, 240, 176, 255};

Color faded(Color color, float alpha)
{
    color.a = static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * color.a);
    return color;
}

// A number from 0 to 1 that looks random but is always the same for the same seed
float scatter(int seed)
{
    const float value = std::sin(static_cast<float>(seed) * 12.9898f) * 43758.547f;
    return value - std::floor(value);
}

void draw_backdrop(World& world, const ScreenFit& fit)
{
    // The painting covers the whole window, also one of another aspect ratio, and is a
    // little larger than it, so that it can sway slowly without showing its edges
    const float cover =
        std::max(fit.window.x / menu_size.x, fit.window.y / menu_size.y) / fit.menu_scale * 1.03f;
    const auto time = static_cast<float>(world.resource<ember::core::Time>().elapsed.count());
    const Vec2 sway{std::sin(time * 0.07f) * 9.0f, std::sin(time * 0.05f + 1.0f) * 4.0f};
    draw_on_page(world, {.atlas = "title",
                         .animation = "backdrop",
                         .position = menu_size * 0.5f + sway,
                         .scale = cover});
}

void draw_mist(World& world, std::span<const MistBank> banks, float time)
{
    const float span = menu_size.x + 2.0f * mist_margin;
    for (const MistBank& bank : banks)
    {
        const float x = std::fmod(bank.offset + time * bank.speed, span) - mist_margin;
        draw_on_page(world, {.atlas = "title",
                             .animation = "mist",
                             .position = {x, bank.y},
                             .scale = bank.scale,
                             .tint = faded(Color::white, bank.alpha)});
    }
}

void draw_lurker(World& world, double time)
{
    draw_on_page(world, {.atlas = "petrovych",
                         .animation = "idle",
                         .time = time * 0.6,
                         .position = lurker_feet,
                         .scale = lurker_scale,
                         .tint = lurker_tint,
                         .is_flipped_x = true});

    const float moment = std::fmod(static_cast<float>(time), glint_period) - glint_start;
    if (moment < 0.0f || moment > glint_length)
    {
        return;
    }
    // Brightens and fades, with a short blink in the middle
    const float rise = std::sin(pi * moment / glint_length);
    const float blink = std::clamp(std::abs(moment - glint_length * 0.55f) / 0.06f, 0.0f, 1.0f);
    const float strength = rise * rise * blink;
    const ScreenFit& fit = world.resource<ScreenFit>();
    const Vec2 eye = page_origin(fit) + (lurker_feet + lurker_eye * lurker_scale) * fit.menu_scale;
    auto& graphics = world.resource<ember::platform::Graphics>();
    graphics.draw_circle(eye, 7.0f * fit.menu_scale, faded(glint_color, strength * 0.12f));
    graphics.draw_circle(eye, 3.5f * fit.menu_scale, faded(glint_color, strength * 0.3f));
    graphics.draw_circle(eye, 1.4f * fit.menu_scale, faded(glint_color, strength));
}

// Spores rise from the floor, swaying, and fade out as they go up
void draw_spores(World& world, float time)
{
    const ScreenFit& fit = world.resource<ScreenFit>();
    const Vec2 origin = page_origin(fit);
    auto& graphics = world.resource<ember::platform::Graphics>();
    constexpr float travel = 860.0f;
    for (int i = 0; i < spore_count; ++i)
    {
        const float speed = 10.0f + scatter(4 * i) * 22.0f;
        const float y =
            menu_size.y + 60.0f - std::fmod(time * speed + scatter(4 * i + 1) * travel, travel);
        const float x = scatter(4 * i + 2) * menu_size.x +
                        std::sin(time * 0.5f + scatter(4 * i + 3) * 2.0f * pi) * 18.0f;
        const float height = 1.0f - y / menu_size.y;
        const float alpha = (0.35f + 0.55f * scatter(4 * i + 1)) *
                            std::clamp(height * 4.0f, 0.0f, 1.0f) *
                            std::clamp((1.0f - height) * 1.6f, 0.0f, 1.0f) *
                            (0.65f + 0.35f * std::sin(time * 2.1f + static_cast<float>(i)));
        const float radius = 1.0f + scatter(4 * i) * 1.6f;
        const Vec2 point = origin + Vec2{x, y} * fit.menu_scale;
        graphics.draw_circle(point, radius * 3.5f * fit.menu_scale,
                             faded(spore_color, alpha * 0.1f));
        graphics.draw_circle(point, radius * fit.menu_scale, faded(spore_color, alpha));
    }
}

} // namespace

void draw_title_scene(World& world)
{
    const Menu& menu = world.resource<Menu>();
    if (menu.state != GameState::Title)
    {
        return;
    }
    const ScreenFit& fit = world.resource<ScreenFit>();
    const double elapsed = world.resource<ember::core::Time>().elapsed.count();
    const auto time = static_cast<float>(elapsed);

    draw_backdrop(world, fit);
    draw_lurker(world, elapsed);
    draw_mist(world, far_mist, time);
    draw_mist(world, near_mist, time);
    draw_spores(world, time);
}

} // namespace game
