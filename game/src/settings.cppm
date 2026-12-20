// The player's settings: fullscreen and volume. They are kept in a JSON file in the user's
// configuration folder, so they stay the same between runs, and are written whenever they
// change in the menu.
export module game.settings;

import ember.ecs;
import std;

export namespace game
{

/// Settings the player chooses in the menu. A world resource.
struct Settings
{
    /// Whether the game covers the whole monitor instead of a 1280×720 window.
    bool is_fullscreen = true;
    /// Volume of everything the game plays, from 0 to 1.
    float volume = 1.0f;
};

/// Where the settings are kept: `$XDG_CONFIG_HOME/pablo/settings.json`, or
/// `~/.config/pablo/settings.json` without it. Empty if neither variable is set.
std::filesystem::path settings_path();

/// Reads the settings file. A missing file gives the defaults; a broken one is logged and
/// gives the defaults too, and values missing in it keep theirs.
Settings load_settings();

/// Writes the settings file, creating its folder. Logs an error if it cannot be written.
void save_settings(const Settings& settings);

/// Puts `Settings` into effect: switches the window to or from fullscreen and sets the
/// volume. Needs the platform plugin.
void apply_settings(ember::ecs::World& world);

} // namespace game
