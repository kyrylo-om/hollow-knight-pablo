module game.menu;

import ember.assets;
import ember.common;
import ember.core;
import ember.debug;
import ember.ecs;
import ember.platform;
import game.screen;
import game.settings;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Vec2;
using ember::ecs::World;
using ember::platform::Graphics;
using ember::platform::Input;
using ember::platform::Key;

constexpr std::string_view font_file = "fonts/EBGaramond12-Regular.ttf";
// Played when the game is started from the title screen
constexpr std::string_view start_sound_file = "sounds/pablo.mp3";

// Pale bone for the text, a dim green-grey for the items not chosen, and the moss of the
// room for the marker of the chosen one
constexpr Color bright{236, 232, 214, 255};
constexpr Color dim{142, 156, 146, 255};
constexpr Color accent{176, 214, 160, 255};
constexpr Color veil_color{5, 9, 8, 255};

// How dark the world is behind each state. The title scene is opaque and needs no veil
// behind its name, only behind the pages opened from it.
constexpr float title_page_veil = 0.6f;
constexpr float pause_veil = 0.68f;
// How quickly the veil and the marker follow, per second
constexpr float veil_rate = 6.0f;
constexpr float marker_rate = 18.0f;
// Seconds the screen takes to fade to black and back
constexpr float fade_out_time = 0.55f;
constexpr float fade_in_time = 0.9f;
// Seconds a page takes to fade in; the title takes longer the first time
constexpr float page_fade = 0.25f;
constexpr float title_fade = 1.6f;

constexpr float volume_step = 0.1f;

// Places on the 1280×720 page, scaled to the window when drawn
// Pablo's mask on both sides of the chosen item, this far from its text, bobbing gently
constexpr float marker_gap = 34.0f;
constexpr float marker_bob = 2.5f;
constexpr float heading_size = 64.0f;
constexpr float item_size = 38.0f;
constexpr float item_spacing = 58.0f;
constexpr float hint_size = 20.0f;
// Half the width of an item that the mouse can point at, and of a row with a value
constexpr float item_half_width = 230.0f;
constexpr float value_row_half_width = 200.0f;
constexpr float controls_size = 28.0f;
constexpr float controls_spacing = 36.0f;
// The title screen's painting has the name of the game and a place for the menu under it,
// on the right
constexpr float title_items_x = 881.0f;
constexpr float title_items_y = 488.0f;
constexpr float title_item_size = 32.0f;
constexpr float title_item_spacing = 45.5f;

enum class Action
{
    Play,
    OpenSettings,
    OpenControls,
    ToTitle,
    Quit,
    Fullscreen,
    Volume,
    Back,
};

struct Item
{
    Action action = Action::Back;
    std::string label;
    // Shown on the right of the row, for items that change a setting
    std::string value;
};

// Where the parts of a page are: the middle of the heading, the rule under it,
// the first item and the column of the items
struct Layout
{
    float heading_y = 0.0f;
    float rule_y = 0.0f;
    float items_y = 0.0f;
    float items_x = menu_size.x / 2.0f;
    float item_size = ::game::item_size;
    float item_spacing = ::game::item_spacing;
};

struct ControlRow
{
    std::string_view action;
    std::string_view keys;
};

constexpr std::array control_rows{
    ControlRow{"Walk", "Arrows"},
    ControlRow{"Jump", "Z"},
    ControlRow{"Swing the hammer", "X"},
    ControlRow{"Dash", "C"},
    ControlRow{"Heal with soul (hold)", "A"},
    ControlRow{"Shoot with soul", "D"},
    ControlRow{"Gun out or away", "G"},
    ControlRow{"Pause", "Escape"},
    ControlRow{"Fullscreen", "F11"},
};

std::vector<Item> page_items(const Menu& menu, const Settings& settings)
{
    switch (menu.page)
    {
        case MenuPage::Main:
            if (menu.state == GameState::Title)
            {
                return {{Action::Play, menu.has_started ? "Continue" : "Start", {}},
                        {Action::OpenSettings, "Settings", {}},
                        {Action::OpenControls, "Controls", {}},
                        {Action::Quit, "Quit", {}}};
            }
            return {{Action::Play, "Resume", {}},
                    {Action::OpenSettings, "Settings", {}},
                    {Action::OpenControls, "Controls", {}},
                    {Action::ToTitle, "Quit to title", {}}};
        case MenuPage::Settings:
            return {{Action::Fullscreen, "Fullscreen", settings.is_fullscreen ? "On" : "Off"},
                    {Action::Volume, "Volume",
                     std::format("{}%", static_cast<int>(std::round(settings.volume * 100.0f)))},
                    {Action::Back, "Back", {}}};
        case MenuPage::Controls:
            return {{Action::Back, "Back", {}}};
    }
    return {};
}

Layout page_layout(const Menu& menu)
{
    if (menu.page == MenuPage::Main && menu.state == GameState::Title)
    {
        return {.items_y = title_items_y,
                .items_x = title_items_x,
                .item_size = title_item_size,
                .item_spacing = title_item_spacing};
    }
    if (menu.page == MenuPage::Controls)
    {
        return {.heading_y = 142.0f,
                .rule_y = 210.0f,
                .items_y =
                    270.0f + controls_spacing * static_cast<float>(control_rows.size()) + 30.0f};
    }
    return {.heading_y = 182.0f, .rule_y = 250.0f, .items_y = 320.0f};
}

std::string_view page_heading(const Menu& menu)
{
    switch (menu.page)
    {
        case MenuPage::Main:
            return "Paused";
        case MenuPage::Settings:
            return "Settings";
        case MenuPage::Controls:
            return "Controls";
    }
    return {};
}

float item_y(const Layout& layout, int index)
{
    return layout.items_y + layout.item_spacing * static_cast<float>(index);
}

// While the debug console has the keyboard, typing must not move through the menu
bool is_typing(const World& world)
{
    const auto* overlay = world.try_resource<ember::debug::DebugOverlay>();
    return overlay != nullptr && overlay->is_console_focused();
}

void show(Menu& menu, GameState state, MenuPage page, int selected)
{
    if (menu.state != state || menu.page != page)
    {
        menu.page_time = 0.0f;
    }
    menu.state = state;
    menu.page = page;
    menu.selected = selected;
    menu.marker = static_cast<float>(selected);
}

// The item of the main page that opens a page, so that going back chooses it again
int main_index_of(MenuPage page)
{
    return page == MenuPage::Controls ? 2 : 1;
}

void change_volume(Settings& settings, float step, bool wraps)
{
    const float steps = std::round((settings.volume + step) / volume_step);
    if (wraps && steps > std::round(1.0f / volume_step))
    {
        settings.volume = 0.0f;
        return;
    }
    settings.volume = std::clamp(steps * volume_step, 0.0f, 1.0f);
}

void play_start_sound(World& world)
{
    // Without a sound device there is no Audio, and the game starts silently
    auto* audio = world.try_resource<ember::platform::Audio>();
    if (audio == nullptr)
    {
        return;
    }
    const auto sound = world.resource<ember::assets::AssetManager>().load_sound(start_sound_file);
    if (!sound)
    {
        ember::core::log_error("the sound {} cannot be loaded", start_sound_file);
        return;
    }
    audio->play_sound(*sound);
}

void settings_changed(World& world)
{
    apply_settings(world);
    save_settings(world.resource<Settings>());
}

// What was chosen happens once the screen is black
void finish_fade(World& world, Menu& menu)
{
    switch (menu.fading_to)
    {
        case FadeTarget::None:
            break;
        case FadeTarget::Game:
            show(menu, GameState::Playing, MenuPage::Main, 0);
            menu.has_started = true;
            break;
        case FadeTarget::Title:
            show(menu, GameState::Title, MenuPage::Main, 0);
            break;
        case FadeTarget::Exit:
            world.resource<ember::core::EventBus>().publish(ember::core::ExitRequested{});
            // The screen stays black until the window closes
            return;
    }
    menu.fading_to = FadeTarget::None;
}

// Confirming an item: Enter, Space, Z or a click
void activate(World& world, Menu& menu, Action action)
{
    Settings& settings = world.resource<Settings>();
    switch (action)
    {
        case Action::Play:
            if (menu.state == GameState::Title)
            {
                play_start_sound(world);
                menu.fading_to = FadeTarget::Game;
            }
            else
            {
                show(menu, GameState::Playing, MenuPage::Main, 0);
            }
            break;
        case Action::OpenSettings:
            show(menu, menu.state, MenuPage::Settings, 0);
            break;
        case Action::OpenControls:
            show(menu, menu.state, MenuPage::Controls, 0);
            break;
        case Action::ToTitle:
            menu.fading_to = FadeTarget::Title;
            break;
        case Action::Quit:
            menu.fading_to = FadeTarget::Exit;
            break;
        case Action::Fullscreen:
            settings.is_fullscreen = !settings.is_fullscreen;
            settings_changed(world);
            break;
        case Action::Volume:
            change_volume(settings, volume_step, true);
            settings_changed(world);
            break;
        case Action::Back:
            show(menu, menu.state, MenuPage::Main, main_index_of(menu.page));
            break;
    }
}

// Left and right change the value of the chosen item
void adjust(World& world, Action action, float direction)
{
    Settings& settings = world.resource<Settings>();
    if (action == Action::Fullscreen)
    {
        settings.is_fullscreen = !settings.is_fullscreen;
    }
    else if (action == Action::Volume)
    {
        change_volume(settings, direction * volume_step, false);
    }
    else
    {
        return;
    }
    settings_changed(world);
}

void go_back(World& world, Menu& menu)
{
    if (menu.page != MenuPage::Main)
    {
        activate(world, menu, Action::Back);
    }
    else if (menu.state == GameState::Paused)
    {
        activate(world, menu, Action::Play);
    }
}

// The point of the 1280×720 page under a point of the window
Vec2 to_view(const ScreenFit& fit, Vec2 point)
{
    const Vec2 origin = (fit.window - menu_size * fit.menu_scale) * 0.5f;
    return (point - origin) / fit.menu_scale;
}

// Index of the item under the mouse, if any
std::optional<int> item_under(const Menu& menu, std::size_t item_count, Vec2 point)
{
    const Layout layout = page_layout(menu);
    for (std::size_t i = 0; i < item_count; ++i)
    {
        const float y = item_y(layout, static_cast<int>(i));
        if (std::abs(point.x - layout.items_x) <= item_half_width &&
            std::abs(point.y - y) <= layout.item_spacing / 2.0f)
        {
            return static_cast<int>(i);
        }
    }
    return std::nullopt;
}

void handle_mouse(World& world, Menu& menu, const std::vector<Item>& items)
{
    const Input& input = world.resource<Input>();
    const Vec2 point = to_view(world.resource<ScreenFit>(), input.mouse_position());
    const std::optional<int> hovered = item_under(menu, items.size(), point);
    if (!hovered)
    {
        return;
    }
    // Only a moving mouse chooses, so a mouse resting on an item does not fight the keys
    if (input.mouse_delta() != Vec2{})
    {
        menu.selected = *hovered;
    }
    if (input.is_mouse_pressed(ember::platform::MouseButton::Left))
    {
        menu.selected = *hovered;
        activate(world, menu, items[static_cast<std::size_t>(*hovered)].action);
    }
}

void handle_keys(World& world, Menu& menu, const std::vector<Item>& items)
{
    const Input& input = world.resource<Input>();
    const auto count = static_cast<int>(items.size());
    if (input.is_action_pressed("menu_back"))
    {
        go_back(world, menu);
    }
    else if (input.is_action_pressed("menu_confirm"))
    {
        activate(world, menu, items[static_cast<std::size_t>(menu.selected)].action);
    }
    else if (input.is_action_pressed("menu_up"))
    {
        menu.selected = (menu.selected + count - 1) % count;
    }
    else if (input.is_action_pressed("menu_down"))
    {
        menu.selected = (menu.selected + 1) % count;
    }
    else if (input.is_action_pressed("menu_left") || input.is_action_pressed("menu_right"))
    {
        const float direction = input.is_action_pressed("menu_left") ? -1.0f : 1.0f;
        adjust(world, items[static_cast<std::size_t>(menu.selected)].action, direction);
    }
}

// Draws on the 1280×720 page, scaled and centered in the window
struct Painter
{
    Graphics& graphics;
    ember::assets::AssetManager& assets;
    const ScreenFit& fit;
    Vec2 origin{};

    Vec2 to_screen(Vec2 point) const
    {
        return origin + point * fit.menu_scale;
    }

    // A font for every size on the screen, so that text is drawn at the size of its glyphs
    // and stays sharp
    std::pair<ember::Handle<ember::Font>, float> font(float size) const
    {
        const float pixels = std::max(std::round(size * fit.menu_scale), 1.0f);
        return {assets.load_font(font_file, static_cast<int>(pixels))
                    .value_or(ember::Handle<ember::Font>{}),
                pixels};
    }

    float width_of(std::string_view text, float size) const
    {
        const auto [handle, pixels] = font(size);
        return graphics.measure_text(text, pixels, handle).x / fit.menu_scale;
    }

    // Draws text with its top-left corner, center or right end at x
    void write(std::string_view text, Vec2 point, float size, Color color, float align) const
    {
        const auto [handle, pixels] = font(size);
        const float width = graphics.measure_text(text, pixels, handle).x;
        const Vec2 at = to_screen(point) - Vec2{width * align, pixels / 2.0f};
        graphics.draw_text(text, {std::round(at.x), std::round(at.y)}, pixels, color, handle);
    }

    void line(Vec2 from, Vec2 to, float thickness, Color color) const
    {
        graphics.draw_line(to_screen(from), to_screen(to), thickness * fit.menu_scale, color);
    }

    void dot(Vec2 center, float radius, Color color) const
    {
        graphics.draw_circle(to_screen(center), radius * fit.menu_scale, color);
    }
};

Color faded(Color color, float alpha)
{
    color.a = static_cast<std::uint8_t>(std::clamp(alpha, 0.0f, 1.0f) * color.a);
    return color;
}

// A thin rule under the heading with a bead in the middle
void draw_rule(const Painter& paint, float y, float alpha)
{
    const float center = menu_size.x / 2.0f;
    paint.line({center - 150.0f, y}, {center - 12.0f, y}, 1.5f, faded(dim, alpha * 0.8f));
    paint.line({center + 12.0f, y}, {center + 150.0f, y}, 1.5f, faded(dim, alpha * 0.8f));
    paint.dot({center, y}, 4.0f, faded(accent, alpha));
}

// Pablo's mask on both sides of the chosen item
void draw_marker(World& world, Vec2 center, float half_width, float alpha)
{
    const auto time = static_cast<float>(world.resource<ember::core::Time>().elapsed.count());
    const float bob = std::sin(time * 3.0f) * marker_bob;
    for (const float side : {-1.0f, 1.0f})
    {
        draw_on_page(world,
                     {.atlas = "title",
                      .animation = "mask",
                      .position = {center.x + side * (half_width + marker_gap), center.y + bob},
                      .tint = faded(Color::white, alpha)});
    }
}

void draw_controls(const Painter& paint, float alpha)
{
    const float center = menu_size.x / 2.0f;
    for (std::size_t i = 0; i < control_rows.size(); ++i)
    {
        const float y = 270.0f + controls_spacing * static_cast<float>(i);
        paint.write(control_rows[i].action, {center - 24.0f, y}, controls_size, faded(dim, alpha),
                    1.0f);
        paint.write(control_rows[i].keys, {center + 24.0f, y}, controls_size, faded(bright, alpha),
                    0.0f);
    }
}

void draw_items(World& world, const Painter& paint, const Menu& menu,
                const std::vector<Item>& items, float alpha)
{
    const Layout layout = page_layout(menu);
    const float center = layout.items_x;
    const float size = layout.item_size;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        const Item& item = items[i];
        const float y = item_y(layout, static_cast<int>(i));
        const Color color = faded(static_cast<int>(i) == menu.selected ? bright : dim, alpha);
        if (item.value.empty())
        {
            paint.write(item.label, {center, y}, size, color, 0.5f);
        }
        else
        {
            paint.write(item.label, {center - value_row_half_width, y}, size, color, 0.0f);
            paint.write(item.value, {center + value_row_half_width, y}, size, color, 1.0f);
        }
    }
    if (items.empty())
    {
        return;
    }
    // The marker slides between items, so it is as wide as the item it is closest to
    const auto nearest = static_cast<std::size_t>(
        std::clamp(std::round(menu.marker), 0.0f, static_cast<float>(items.size() - 1)));
    const Item& item = items[nearest];
    const float half_width =
        item.value.empty() ? paint.width_of(item.label, size) / 2.0f : value_row_half_width;
    const float y = layout.items_y + layout.item_spacing * menu.marker;
    draw_marker(world, {center, y}, half_width, alpha);
}

// The heading, the items and the hint of the page on show
void draw_page(World& world, const Menu& menu)
{
    const ScreenFit& fit = world.resource<ScreenFit>();
    const Painter paint{.graphics = world.resource<Graphics>(),
                        .assets = world.resource<ember::assets::AssetManager>(),
                        .fit = fit,
                        .origin = page_origin(fit)};
    const bool is_title = menu.state == GameState::Title && menu.page == MenuPage::Main;
    // The title fades in slowly the first time; later pages fade in quickly
    const float fade = is_title && !menu.has_started ? title_fade : page_fade;
    const float alpha = std::min(menu.page_time / fade, 1.0f);
    const Layout layout = page_layout(menu);
    const float center = menu_size.x / 2.0f;

    // The name of the game is in the painting of the title screen
    if (!is_title)
    {
        paint.write(page_heading(menu), {center, layout.heading_y}, heading_size,
                    faded(bright, alpha), 0.5f);
        draw_rule(paint, layout.rule_y, alpha);
    }
    if (menu.page == MenuPage::Controls)
    {
        draw_controls(paint, alpha);
    }
    draw_items(world, paint, menu, page_items(menu, world.resource<Settings>()), alpha);

    std::string_view hint = "Up, Down: choose     Enter: confirm     Escape: back";
    if (menu.page == MenuPage::Settings)
    {
        hint = "Up, Down: choose     Left, Right: change     Escape: back";
    }
    else if (is_title)
    {
        hint = "Up, Down: choose     Enter: confirm";
    }
    // On the title screen the hint stays under the menu, away from the bright floor of the
    // painting
    paint.write(hint, {is_title ? layout.items_x : center, menu_size.y - 40.0f}, hint_size,
                faded(dim, alpha * 0.8f), 0.5f);
}

} // namespace

bool is_playing(const World& world)
{
    const Menu* menu = world.try_resource<Menu>();
    return menu == nullptr || menu->state == GameState::Playing;
}

ember::core::System while_playing(ember::core::System system)
{
    return [system = std::move(system)](World& world) mutable
    {
        if (is_playing(world))
        {
            system(world);
        }
    };
}

ember::core::System unless_paused(ember::core::System system)
{
    return [system = std::move(system)](World& world) mutable
    {
        const Menu* menu = world.try_resource<Menu>();
        if (menu == nullptr || menu->state != GameState::Paused)
        {
            system(world);
        }
    };
}

void bind_menu_keys(World& world)
{
    world.insert_resource(Menu{});
    Input& input = world.resource<Input>();
    input.bind("menu_up", Key::Up);
    input.bind("menu_up", Key::W);
    input.bind("menu_down", Key::Down);
    input.bind("menu_down", Key::S);
    input.bind("menu_left", Key::Left);
    input.bind("menu_left", Key::A);
    input.bind("menu_right", Key::Right);
    input.bind("menu_right", Key::D);
    input.bind("menu_confirm", Key::Enter);
    input.bind("menu_confirm", Key::Space);
    input.bind("menu_confirm", Key::Z);
    input.bind("menu_back", Key::Escape);
    input.bind("menu_back", Key::Backspace);
    input.bind("pause", Key::Escape);
    input.bind("fullscreen", Key::F11);
}

void run_menu(World& world)
{
    Menu& menu = world.resource<Menu>();
    const float dt = world.resource<ember::core::Time>().delta.count();
    menu.page_time += dt;
    float wanted_veil = 0.0f;
    if (menu.state == GameState::Title && menu.page != MenuPage::Main)
    {
        wanted_veil = title_page_veil;
    }
    else if (menu.state == GameState::Paused)
    {
        wanted_veil = pause_veil;
    }
    menu.veil += (wanted_veil - menu.veil) * (1.0f - std::exp(-veil_rate * dt));
    menu.marker +=
        (static_cast<float>(menu.selected) - menu.marker) * (1.0f - std::exp(-marker_rate * dt));

    // Nothing can be chosen while the screen fades out
    if (menu.fading_to != FadeTarget::None)
    {
        menu.blackout = std::min(menu.blackout + dt / fade_out_time, 1.0f);
        if (menu.blackout >= 1.0f)
        {
            finish_fade(world, menu);
        }
        return;
    }
    menu.blackout = std::max(menu.blackout - dt / fade_in_time, 0.0f);

    if (is_typing(world))
    {
        return;
    }
    const Input& input = world.resource<Input>();
    if (input.is_action_pressed("fullscreen"))
    {
        Settings& settings = world.resource<Settings>();
        settings.is_fullscreen = !settings.is_fullscreen;
        settings_changed(world);
    }
    if (menu.state == GameState::Playing)
    {
        if (input.is_action_pressed("pause"))
        {
            show(menu, GameState::Paused, MenuPage::Main, 0);
        }
        return;
    }

    const std::vector<Item> items = page_items(menu, world.resource<Settings>());
    if (items.empty())
    {
        return;
    }
    menu.selected = std::clamp(menu.selected, 0, static_cast<int>(items.size()) - 1);
    const MenuPage page = menu.page;
    const GameState state = menu.state;
    handle_keys(world, menu, items);
    // The keys may have opened another page; its items are not the ones under the mouse
    if (menu.page == page && menu.state == state)
    {
        handle_mouse(world, menu, items);
    }
}

void hold_bodies_still(World& world)
{
    Menu& menu = world.resource<Menu>();
    if (menu.state == GameState::Playing)
    {
        if (menu.is_holding)
        {
            for (const HeldBody& body : menu.held)
            {
                if (auto* velocity = world.try_get<ember::ecs::Velocity>(body.entity))
                {
                    velocity->value = body.velocity;
                }
            }
            menu.held.clear();
            menu.is_holding = false;
        }
        return;
    }
    if (!menu.is_holding)
    {
        menu.is_holding = true;
        for (auto [entity, velocity] : world.view<const ember::ecs::Velocity>())
        {
            menu.held.push_back({.entity = entity, .velocity = velocity.value});
        }
    }
    for (auto [entity, velocity] : world.view<ember::ecs::Velocity>())
    {
        velocity.value = {};
    }
}

void draw_menu(World& world)
{
    const Menu& menu = world.resource<Menu>();
    const ScreenFit& fit = world.resource<ScreenFit>();
    Graphics& graphics = world.resource<Graphics>();
    if (menu.veil > 0.005f)
    {
        graphics.draw_rect({.position = {}, .size = fit.window}, faded(veil_color, menu.veil));
    }
    if (menu.state != GameState::Playing)
    {
        draw_page(world, menu);
    }
    if (menu.blackout > 0.0f)
    {
        graphics.draw_rect({.position = {}, .size = fit.window},
                           faded(Color{0, 0, 0, 255}, menu.blackout));
    }
}

} // namespace game
