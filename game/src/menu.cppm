// The title screen, the pause menu and the pages they open: settings and controls.
//
// The game opens from black on the title screen, which hides the room behind its own scene
// (game.title). Starting the game, going back to the title and quitting fade through black.
// Escape pauses the game and opens the same menu over the dimmed room. While the menu is open
// the world stands still: the systems of the game are wrapped with `while_playing` or
// `unless_paused`, and `hold_bodies_still` keeps the physics bodies where they are. Only the
// spores keep drifting.
//
// The menu works with the keyboard (arrows or W/S to choose, Enter, Space or Z to confirm,
// left and right to change a value, Escape or Backspace to go back) and with the mouse.
export module game.menu;

import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import std;

export namespace game
{

/// What the game is doing.
enum class GameState
{
    /// The title screen, before the game starts or after leaving it.
    Title,
    /// Pablo is played.
    Playing,
    /// The pause menu is open over the stopped game.
    Paused,
};

/// A page of the menu.
enum class MenuPage
{
    /// Start or resume, the other pages, leave.
    Main,
    /// Fullscreen and volume.
    Settings,
    /// The keys of the game.
    Controls,
};

/// What happens once the screen has faded to black.
enum class FadeTarget
{
    /// Nothing; the screen is fading in or clear.
    None,
    /// The game starts or goes on.
    Game,
    /// The title screen opens.
    Title,
    /// The game closes.
    Exit,
};

/// A physics body's velocity from the moment the world stopped, given back when it goes on.
struct HeldBody
{
    ember::ecs::Entity entity{};
    ember::Vec2 velocity{};
};

/// State of the menu. A world resource, inserted by `bind_menu_keys`.
struct Menu
{
    GameState state = GameState::Title;
    MenuPage page = MenuPage::Main;
    /// Index of the chosen item on the page.
    int selected = 0;
    /// Whether the game was started, so the title screen offers to continue it.
    bool has_started = false;
    /// How dark the layer over the world is, from 0 to 1; follows the state smoothly.
    float veil = 0.0f;
    /// How black the screen is, from 0 to 1: it fades to black while `fading_to` is set and
    /// back in afterwards.
    float blackout = 1.0f;
    FadeTarget fading_to = FadeTarget::None;
    /// Seconds since the page was opened, for its fade-in.
    float page_time = 0.0f;
    /// Moves from the chosen item's old place to its new one, in items.
    float marker = 0.0f;
    /// Whether the bodies are held still, and their velocities from before.
    bool is_holding = false;
    std::vector<HeldBody> held;
};

/// Returns true while Pablo is played: not on the title screen and not paused.
bool is_playing(const ember::ecs::World& world);

/// Wraps a system so that it runs only while Pablo is played.
ember::core::System while_playing(ember::core::System system);

/// Wraps a system so that it runs except while the game is paused, also on the title screen.
ember::core::System unless_paused(ember::core::System system);

/// Inserts `Menu` and binds the keys of the menu, pausing and fullscreen (F11).
/// `Stage::Startup`.
void bind_menu_keys(ember::ecs::World& world);

/// Reads the keys and the mouse, moves through the menu and changes the settings.
/// `Stage::PreUpdate`, after `read_player_input`, so that the key that closes the menu does
/// not also reach Pablo.
void run_menu(ember::ecs::World& world);

/// Holds the physics bodies still while the game is not played, and gives them back their
/// velocities when it goes on. `Stage::FixedUpdate`, before the systems that move bodies.
void hold_bodies_still(ember::ecs::World& world);

/// Draws the menu over the world. `Stage::Render`, after the world and the particles.
void draw_menu(ember::ecs::World& world);

} // namespace game
