module game.hud;

import ember.assets;
import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import ember.render;
import game.level;
import game.petrovych;
import game.player;
import game.screen;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Vec2;
using ember::ecs::World;
using ember::platform::Graphics;

constexpr std::string_view font_file = "fonts/EBGaramond12-Regular.ttf";
constexpr std::string_view boss_name = "Petrovych";

// The vessel in the corner and the masks under the stroke that reaches from it, in units of
// the menu page from the top-left corner of the window. The art is drawn twice as large as the
// page, so that it stays sharp on a large monitor.
constexpr std::string_view hud_atlas = "hud";
constexpr float art_scale = 0.5f;
constexpr Vec2 vessel_center{74.0f, 74.0f};
constexpr Vec2 first_mask{144.0f, 70.0f};
constexpr float mask_spacing = 52.0f;
// Seconds a mask given back swells
constexpr float refill_time = 0.3f;
// How quickly the soul in the vessel rises and sinks, in parts of the vessel per second
constexpr float soul_speed = 1.5f;
constexpr Vec2 shadow_offset{0.0f, 3.0f};

// The bar of the boss, in units of the menu page, centered at the bottom of the window
constexpr float bar_width = 560.0f;
constexpr float bar_height = 9.0f;
constexpr float bar_bottom = 30.0f;
constexpr float bar_border = 3.0f;
constexpr float name_size = 26.0f;
constexpr float name_gap = 20.0f;
constexpr Color name_color{236, 232, 214, 255};
constexpr Color name_shadow{0, 0, 0, 170};
constexpr Color bar_back{6, 10, 9, 210};
constexpr Color calm_fill{176, 58, 44, 255};
constexpr Color rage_fill{222, 92, 38, 255};
constexpr Color trail_color{238, 214, 186, 255};
// How quickly the bar fades in and out, per second; how long the trail waits after a blow,
// and how quickly it then follows, in parts of the bar per second
constexpr float bar_fade_speed = 2.5f;
constexpr float trail_wait = 0.4f;
constexpr float trail_speed = 0.6f;

// The title of the boss in the bottom-right corner, in units of the menu page: its margins from
// the edges of the window, and how far the name is above the line under it. It ends above the
// bar, which appears together with it.
constexpr std::string_view title_name = "PETROVYCH";
constexpr std::string_view title_epithet = "THE KAPUSTOCHKA DEVOURER";
constexpr Vec2 title_margin{44.0f, 50.0f};
constexpr float title_name_size = 72.0f;
constexpr float title_epithet_size = 22.0f;
constexpr float title_name_rise = 22.0f;
// Seconds the title takes to appear, stays and takes to vanish
constexpr float title_appear = 0.8f;
constexpr float title_stay = 3.2f;
constexpr float title_vanish = 1.2f;

// The health written above an enemy in debug builds, in world units above its feet
constexpr float label_height = 355.0f;
constexpr float label_size = 24.0f;
constexpr Color label_color{255, 236, 140, 255};

// The change of one of Pablo's masks that is still being shown
struct MaskChange
{
    float since = 1000.0f;
    bool is_lost = false;
};

struct HudState
{
    std::vector<MaskChange> masks;
    int health = -1;
    // Part of the vessel that the soul fills, which rises and sinks smoothly to the soul he has
    float soul_part = 0.0f;
    float bar_alpha = 0.0f;
    // Parts of the boss' health shown by the fill and by the trail behind it
    float boss_part = 1.0f;
    float trail_part = 1.0f;
    float trail_wait_left = 0.0f;
    bool is_raging = false;
    // Whether the boss was fighting in the last frame, and the seconds since his title started
    // to appear
    bool was_fighting = false;
    float title_time = title_appear + title_stay + title_vanish;
};

const Petrovych* find_boss(const World& world)
{
    for (const auto [entity, boss] : world.view<const Petrovych>())
    {
        return &boss;
    }
    return nullptr;
}

bool is_fighting(const Petrovych& boss)
{
    return boss.act != PetrovychAct::Waiting && boss.act != PetrovychAct::Dead;
}

void track_masks(World& world, HudState& hud, float dt)
{
    const Level* level = world.try_resource<Level>();
    const Player* player = level == nullptr ? nullptr : world.try_get<Player>(level->player);
    if (player == nullptr)
    {
        return;
    }
    const MovementTuning& t = movement_tuning(world);
    const int max = std::max(t.max_health, 0);
    hud.masks.resize(static_cast<std::size_t>(max));
    for (MaskChange& mask : hud.masks)
    {
        mask.since += dt;
    }
    const float soul = t.soul_max > 0.0f ? std::clamp(player->soul / t.soul_max, 0.0f, 1.0f) : 0.0f;
    const float step = soul_speed * dt;
    hud.soul_part = std::clamp(soul, hud.soul_part - step, hud.soul_part + step);
    const int health = std::clamp(player->health, 0, max);
    // The tuning may have lowered his health while the game runs
    hud.health = std::min(hud.health, max);
    if (hud.health >= 0 && health != hud.health)
    {
        for (int i = std::min(health, hud.health); i < std::max(health, hud.health); ++i)
        {
            hud.masks[static_cast<std::size_t>(i)] = {.since = 0.0f,
                                                      .is_lost = health < hud.health};
        }
    }
    hud.health = health;
}

void track_boss(World& world, HudState& hud, float dt)
{
    const Petrovych* boss = find_boss(world);
    const bool is_shown = boss != nullptr && is_fighting(*boss);
    const float fade = bar_fade_speed * dt;
    hud.bar_alpha = std::clamp(hud.bar_alpha + (is_shown ? fade : -fade), 0.0f, 1.0f);
    // The fight starts when the gates shut behind Pablo
    hud.title_time = is_shown && !hud.was_fighting ? 0.0f : hud.title_time + dt;
    hud.was_fighting = is_shown;
    if (boss == nullptr)
    {
        return;
    }
    const int max = std::max(petrovych_tuning(world).health, 1);
    const float part =
        std::clamp(static_cast<float>(boss->health) / static_cast<float>(max), 0.0f, 1.0f);
    hud.is_raging = boss->is_raging;
    // A boss that starts again comes back with a full bar and no trail
    if (part > hud.boss_part || boss->act == PetrovychAct::Waiting)
    {
        hud.trail_part = part;
    }
    else if (part < hud.boss_part)
    {
        hud.trail_wait_left = trail_wait;
    }
    hud.boss_part = part;
    hud.trail_wait_left -= dt;
    if (hud.trail_wait_left <= 0.0f)
    {
        hud.trail_part = std::max(hud.trail_part - trail_speed * dt, hud.boss_part);
    }
}

Color faded(Color color, float alpha)
{
    color.a = static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * color.a);
    return color;
}

std::pair<ember::Handle<ember::Font>, float> font(World& world, float size)
{
    const float pixels = std::max(std::round(size), 1.0f);
    return {world.resource<ember::assets::AssetManager>()
                .load_font(font_file, static_cast<int>(pixels))
                .value_or(ember::Handle<ember::Font>{}),
            pixels};
}

// Writes a line of text so that the point `anchor` of it, from {0, 0} in its top-left corner to
// {1, 1} in the bottom-right one, is at a point of the screen
void write_at(World& world, std::string_view text, Vec2 point, Vec2 anchor, float size, Color color)
{
    Graphics& graphics = world.resource<Graphics>();
    const auto [handle, pixels] = font(world, size);
    const Vec2 extent = graphics.measure_text(text, pixels, handle);
    const Vec2 at{point.x - extent.x * anchor.x, point.y - extent.y * anchor.y};
    graphics.draw_text(text, {std::round(at.x), std::round(at.y)}, pixels, color, handle);
}

void write_centered(World& world, std::string_view text, Vec2 center, float size, Color color)
{
    write_at(world, text, center, {0.5f, 0.5f}, size, color);
}

// The frame of an animation shown `time` seconds after it started, or nothing once an
// animation that does not loop is over
const AtlasFrame* frame_at(const SpriteAtlas& atlas, std::string_view name, float time)
{
    const AtlasAnimation* animation = atlas.find_animation(name);
    if (animation == nullptr || animation->frames.empty())
    {
        return nullptr;
    }
    for (std::size_t i = 0; i < animation->frames.size(); ++i)
    {
        if (time < animation->durations[i] ||
            (animation->is_looping && i + 1 == animation->frames.size()))
        {
            return &atlas.file.frames[static_cast<std::size_t>(animation->frames[i])];
        }
        time -= animation->durations[i];
    }
    return nullptr;
}

// Draws a frame with its pivot on a point of the screen; with `part` below 1, only that part
// of it from the bottom up
void draw_art(Graphics& graphics, const SpriteAtlas& atlas, const AtlasFrame* frame, Vec2 pivot,
              float scale, float part = 1.0f)
{
    if (frame == nullptr || part <= 0.0f)
    {
        return;
    }
    const float cut = frame->height * (1.0f - part);
    const Vec2 size{frame->width, frame->height - cut};
    const Vec2 corner = pivot + Vec2{-frame->pivot_x, cut - frame->pivot_y} * scale;
    graphics.draw_texture(atlas.texture,
                          {.source = {.position = {frame->x, frame->y + cut}, .size = size},
                           .position = corner + size * (scale / 2.0f),
                           .scale = {scale, scale}});
}

void draw_masks(World& world, const HudState& hud, float unit)
{
    const auto* atlases = world.try_resource<SpriteAtlases>();
    const SpriteAtlas* atlas = atlases == nullptr ? nullptr : atlases->find(hud_atlas);
    if (atlas == nullptr || hud.health < 0)
    {
        return;
    }
    Graphics& graphics = world.resource<Graphics>();
    const float scale = art_scale * unit;
    draw_art(graphics, *atlas, frame_at(*atlas, "vessel", 0.0f), vessel_center * unit, scale);
    draw_art(graphics, *atlas, frame_at(*atlas, "soul", 0.0f), vessel_center * unit, scale,
             hud.soul_part);
    for (std::size_t i = 0; i < hud.masks.size(); ++i)
    {
        const MaskChange& change = hud.masks[i];
        const Vec2 pivot = (first_mask + Vec2{mask_spacing * static_cast<float>(i), 0.0f}) * unit;
        if (static_cast<int>(i) < hud.health)
        {
            const float swell = std::max(1.0f - change.since / refill_time, 0.0f);
            draw_art(graphics, *atlas, frame_at(*atlas, "mask", 0.0f), pivot,
                     scale * (1.0f + 0.3f * swell));
            continue;
        }
        draw_art(graphics, *atlas, frame_at(*atlas, "mask_empty", 0.0f), pivot, scale);
        if (change.is_lost)
        {
            draw_art(graphics, *atlas, frame_at(*atlas, "mask_break", change.since), pivot, scale);
        }
    }
}

void draw_boss_bar(World& world, const HudState& hud, const ScreenFit& fit, float unit)
{
    if (hud.bar_alpha <= 0.0f)
    {
        return;
    }
    Graphics& graphics = world.resource<Graphics>();
    const float alpha = hud.bar_alpha * hud.bar_alpha;
    const Vec2 size = Vec2{bar_width, bar_height} * unit;
    const Vec2 corner{std::round((fit.window.x - size.x) / 2.0f),
                      std::round(fit.window.y - (bar_bottom + bar_height) * unit)};
    const Vec2 border{bar_border * unit, bar_border * unit};
    graphics.draw_rect({.position = corner - border, .size = size + border * 2.0f},
                       faded(bar_back, alpha));
    graphics.draw_rect({.position = corner, .size = {size.x * hud.trail_part, size.y}},
                       faded(trail_color, alpha));
    graphics.draw_rect({.position = corner, .size = {size.x * hud.boss_part, size.y}},
                       faded(hud.is_raging ? rage_fill : calm_fill, alpha));
    const Vec2 name_center{fit.window.x / 2.0f, corner.y - name_gap * unit};
    write_centered(world, boss_name, name_center + shadow_offset * unit * 0.6f, name_size * unit,
                   faded(name_shadow, alpha));
    write_centered(world, boss_name, name_center, name_size * unit, faded(name_color, alpha));
}

void draw_title(World& world, const HudState& hud, const ScreenFit& fit, float unit)
{
    const float left = title_appear + title_stay + title_vanish - hud.title_time;
    if (left <= 0.0f)
    {
        return;
    }
    const float alpha = std::min({hud.title_time / title_appear, left / title_vanish, 1.0f});
    const Vec2 corner = fit.window - title_margin * unit;
    const Vec2 shadow = shadow_offset * unit;
    const auto write = [&](std::string_view text, Vec2 point, float size)
    {
        constexpr Vec2 bottom_right{1.0f, 1.0f};
        write_at(world, text, point + shadow, bottom_right, size * unit, faded(name_shadow, alpha));
        write_at(world, text, point, bottom_right, size * unit, faded(name_color, alpha));
    };
    write(title_name, corner - Vec2{0.0f, title_name_rise * unit}, title_name_size);
    write(title_epithet, corner, title_epithet_size);
}

#if GAME_DEBUG
// The health of every enemy, written above its feet
void draw_enemy_health(World& world, const ScreenFit& fit)
{
    const auto* active = world.try_resource<ember::render::ActiveCamera>();
    const auto* camera =
        active == nullptr ? nullptr : world.try_get<ember::ecs::Camera>(active->entity);
    if (camera == nullptr)
    {
        return;
    }
    const ember::platform::View view{
        .target = camera->position, .offset = fit.window / 2.0f, .zoom = camera->zoom};
    const int max = petrovych_tuning(world).health;
    for (const auto [entity, boss, transform] :
         world.view<const Petrovych, const ember::ecs::Transform>())
    {
        if (boss.act == PetrovychAct::Dead)
        {
            continue;
        }
        const Vec2 point =
            ember::platform::world_to_screen(view, transform.position - Vec2{0.0f, label_height});
        write_centered(world, std::format("{} / {}", boss.health, max), point,
                       label_size * fit.scale, label_color);
    }
}
#endif

} // namespace

void track_health(World& world)
{
    if (world.try_resource<HudState>() == nullptr)
    {
        world.insert_resource(HudState{});
    }
    HudState& hud = world.resource<HudState>();
    const float dt = world.resource<ember::core::Time>().delta.count();
    track_masks(world, hud, dt);
    track_boss(world, hud, dt);
}

void draw_hud(World& world)
{
    const HudState* hud = world.try_resource<HudState>();
    const ScreenFit* fit = world.try_resource<ScreenFit>();
    if (hud == nullptr || fit == nullptr)
    {
        return;
    }
#if GAME_DEBUG
    draw_enemy_health(world, *fit);
#endif
    draw_masks(world, *hud, fit->menu_scale);
    draw_boss_bar(world, *hud, *fit, fit->menu_scale);
    draw_title(world, *hud, *fit, fit->menu_scale);
}

} // namespace game
