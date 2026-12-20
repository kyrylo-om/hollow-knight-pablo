// The game's files. Everything in assets/ is embedded into the executable when it is built,
// so the game runs on its own. Debug builds also read assets/ from disk at startup and again
// whenever a file there changes, so art, levels and tuning change while the game runs.
export module game.assets;

import ember.core;
import ember.ecs;
import std;

export namespace game
{

/// A file of assets/, embedded into the executable when it is built.
struct EmbeddedFile
{
    /// Path relative to assets/ with forward slashes, such as "sprites/pablo.png".
    std::string_view name;
    /// Contents of the file.
    std::span<const unsigned char> bytes;
};

/// Every file of assets/ except those whose name starts with "." or "_". The build generates
/// this function from the folder (see game/CMakeLists.txt), so new files need no code.
std::span<const EmbeddedFile> embedded_files();

/// Names of all files in the asset catalog. The catalog cannot list its files, so they are
/// collected here as they are added.
struct AssetNames
{
    /// Sorted, without duplicates.
    std::vector<std::string> names;

    /// Names that start with `prefix` and end with `suffix`, such as "sprites/" and ".json".
    std::vector<std::string_view> matching(std::string_view prefix, std::string_view suffix) const;
};

/// Grows by one every time the files are read again. Code that builds something from the
/// files keeps the value it built from and builds again when it changes; starting from -1
/// builds in the first frame.
struct AssetVersion
{
    int value = 0;
};

/// Settings of `GameAssetsPlugin`.
struct GameAssetsSettings
{
    /// Folder whose files replace the embedded ones, read at startup and whenever they
    /// change. Empty for none, as in release builds.
    std::filesystem::path live_folder{};
    /// How often the live folder is checked for changes.
    ember::core::Seconds poll_interval{0.5f};
};

/// Puts the game's files into the `ember::assets::AssetCatalog` and inserts `AssetNames` and
/// `AssetVersion`. Add it after `ember::assets::AssetsPlugin`.
struct GameAssetsPlugin
{
    GameAssetsSettings settings{};

    void build(ember::core::Application& app) const;
};

/// Reads the live folder again now, as if a file had changed. Does nothing without one.
void reload_assets(ember::ecs::World& world);

/// Plays a sound file of the catalog once, such as "sounds/pablo.mp3". Without a sound device
/// the game runs silently and this does nothing; a file that cannot be loaded is logged.
void play_sound(ember::ecs::World& world, std::string_view file);

} // namespace game
