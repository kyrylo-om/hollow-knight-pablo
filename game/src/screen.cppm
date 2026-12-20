// How the view of the game fits the window. The game is laid out for a 1280×720 screen; a
// larger window, such as a fullscreen monitor, shows the same part of the world scaled up,
// and the menus grow with it.
export module game.screen;

import ember.common;
import ember.ecs;
import std;

export namespace game
{

/// Part of the world the game is laid out for, in world units. At least this much is always
/// visible; a window with another aspect ratio shows more in one direction.
inline constexpr ember::Vec2 view_size{1280.0f, 720.0f};

/// How the view fits the window. A world resource, updated every frame by `fit_screen`.
struct ScreenFit
{
    /// Screen pixels per world unit: 1 in a 1280×720 window, 1.5 on a 1920×1080 monitor.
    float scale = 1.0f;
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

/// Returns where the top-left corner of the view is in the window. The view is centered, so
/// a window of another aspect ratio has empty bands on two sides.
ember::Vec2 view_origin(const ScreenFit& fit);

/// A frame of a sprite sheet drawn on the view rather than in the world, such as the art of
/// the title screen.
struct ViewSprite
{
    /// Name of the sprite sheet, such as "title".
    std::string_view atlas;
    std::string_view animation;
    /// Seconds into the animation; a looping animation starts over, another one stays on its
    /// last frame.
    double time = 0.0;
    /// Where the pivot of the frame goes, on the view.
    ember::Vec2 position{};
    /// Size relative to the view; at 1 a pixel of the frame covers a pixel of the view.
    float scale = 1.0f;
    /// Color multiplied with the frame; its alpha fades it.
    ember::Color tint = ember::Color::white;
    /// Whether the frame is mirrored around its pivot.
    bool is_flipped_x = false;
};

/// Draws a frame of a sprite sheet on the view, scaled with it. Draws nothing while the sheet
/// or the animation is missing, so that a broken asset file does not stop the game.
void draw_on_view(ember::ecs::World& world, const ViewSprite& sprite);

} // namespace game
