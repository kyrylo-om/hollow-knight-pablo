// How the view of the game fits the window. The world is laid out for a screen of 1600×900 and
// the menus for one of 1280×720; a larger window, such as a fullscreen monitor, shows the same,
// scaled up.
export module game.screen;

import ember.common;
import ember.ecs;

export namespace game
{

/// Part of the world the game is laid out for, in world units. A window with another aspect ratio
/// shows more in one direction.
inline constexpr ember::Vec2 view_size{1600.0f, 900.0f};
/// The most that a window with another aspect ratio may show. The rooms and their backgrounds
/// are not larger, so a very wide or tall window shows less than `view_size` in the other
/// direction instead.
inline constexpr ember::Vec2 largest_view{1780.0f, 1000.0f};
/// Size of the screen the menus are laid out for.
inline constexpr ember::Vec2 menu_size{1280.0f, 720.0f};

/// How the view fits the window. A world resource, updated every frame by `fit_screen`.
struct ScreenFit
{
    /// Screen pixels per world unit: 1 in a 1600×900 window, 1.2 on a 1920×1080 monitor.
    float scale = 1.0f;
    /// Screen pixels per unit of the menus. The stalks between two rooms use it too.
    float menu_scale = 1.0f;
    /// Size of the window in pixels.
    ember::Vec2 window = view_size;
};

/// Inserts `ScreenFit` and updates it from the window. `Stage::PreUpdate`, first.
void fit_screen(ember::ecs::World& world);

/// Rounds a point in world units so that it falls on a whole screen pixel when the camera
/// does too. Drawing art from whole pixels keeps it from shimmering while it moves.
/// @param point Point in world units.
/// @param scale Screen pixels per world unit, `ScreenFit::scale`.
ember::Vec2 snap_to_pixels(ember::Vec2 point, float scale);

} // namespace game
