module game.assets;

import ember.assets;
import ember.core;
import ember.ecs;
import ember.platform;
import std;

namespace game
{
namespace
{

namespace fs = std::filesystem;

using ember::assets::AssetCatalog;
using ember::core::Seconds;
using ember::ecs::World;

/// The live folder and what it looked like when it was last read.
struct LiveFolder
{
    fs::path path;
    Seconds poll_interval{};
    Seconds until_poll{};
    fs::file_time_type newest{};
    std::size_t file_count = 0;
};

/// What a scan of the live folder found.
struct FolderContents
{
    // Not {}: the clock of the file system counts from the year 2174, so times today are negative
    fs::file_time_type newest = fs::file_time_type::min();
    std::size_t file_count = 0;
    std::vector<std::string> names;
};

// Same rule as the build uses for embedding: a "." or "_" at the start of any part of the
// path leaves the file out.
bool is_ignored(const fs::path& relative)
{
    return std::ranges::any_of(relative, [](const fs::path& part)
                               { return part.native().starts_with('.') ||
                                        part.native().starts_with('_'); });
}

FolderContents scan(const fs::path& folder)
{
    FolderContents contents;
    std::error_code error;
    for (fs::recursive_directory_iterator it{folder, error}, end; !error && it != end;
         it.increment(error))
    {
        if (!it->is_regular_file(error))
        {
            continue;
        }
        const fs::path relative = it->path().lexically_relative(folder);
        if (is_ignored(relative))
        {
            continue;
        }
        ++contents.file_count;
        contents.newest = std::max(contents.newest, it->last_write_time(error));
        contents.names.push_back(relative.generic_string());
    }
    return contents;
}

void add_names(AssetNames& names, std::vector<std::string> added)
{
    names.names.insert(names.names.end(), std::make_move_iterator(added.begin()),
                       std::make_move_iterator(added.end()));
    std::ranges::sort(names.names);
    const auto duplicates = std::ranges::unique(names.names);
    names.names.erase(duplicates.begin(), duplicates.end());
}

void read_live_folder(World& world, LiveFolder& live)
{
    FolderContents contents = scan(live.path);
    const std::expected<std::size_t, ember::assets::AssetError> count =
        world.resource<AssetCatalog>().add_directory(live.path);
    if (!count)
    {
        ember::core::log_warning("{} cannot be read; the game keeps the files it has",
                                 live.path.string());
        return;
    }
    live.newest = contents.newest;
    live.file_count = contents.file_count;
    add_names(world.resource<AssetNames>(), std::move(contents.names));

    // Textures and sounds decoded from the old files are freed. Code that uses them sees the
    // new version and loads them again from the new files.
    world.resource<ember::assets::AssetManager>().clear();
    ++world.resource<AssetVersion>().value;
    ember::core::log_info("read {} files from {}", *count, live.path.string());
}

void watch_live_folder(World& world)
{
    LiveFolder& live = world.resource<LiveFolder>();
    live.until_poll -= world.resource<ember::core::Time>().delta;
    if (live.until_poll > Seconds::zero())
    {
        return;
    }
    live.until_poll = live.poll_interval;
    const FolderContents contents = scan(live.path);
    if (contents.newest != live.newest || contents.file_count != live.file_count)
    {
        read_live_folder(world, live);
    }
}

} // namespace

std::vector<std::string_view> AssetNames::matching(std::string_view prefix,
                                                   std::string_view suffix) const
{
    std::vector<std::string_view> found;
    for (const std::string& name : names)
    {
        if (name.starts_with(prefix) && name.ends_with(suffix))
        {
            found.emplace_back(name);
        }
    }
    return found;
}

void GameAssetsPlugin::build(ember::core::Application& app) const
{
    World& world = app.world();
    AssetCatalog& catalog = world.resource<AssetCatalog>();
    std::vector<std::string> names;
    for (const EmbeddedFile& file : embedded_files())
    {
        catalog.add(file.name, std::as_bytes(file.bytes));
        names.emplace_back(file.name);
    }
    add_names(world.insert_resource(AssetNames{}), std::move(names));
    world.insert_resource(AssetVersion{});

    if (settings.live_folder.empty())
    {
        return;
    }
    if (!fs::is_directory(settings.live_folder))
    {
        ember::core::log_warning("{} is not a folder; only the embedded files are used",
                                 settings.live_folder.string());
        return;
    }
    LiveFolder& live = world.insert_resource(
        LiveFolder{.path = settings.live_folder, .poll_interval = settings.poll_interval});
    read_live_folder(world, live);
    app.add_system(ember::core::Stage::PreUpdate, "watch_live_folder", watch_live_folder);
}

void reload_assets(World& world)
{
    if (LiveFolder* live = world.try_resource<LiveFolder>(); live != nullptr)
    {
        read_live_folder(world, *live);
    }
}

void play_sound(World& world, std::string_view file)
{
    auto* audio = world.try_resource<ember::platform::Audio>();
    if (audio == nullptr)
    {
        return;
    }
    const auto sound = world.resource<ember::assets::AssetManager>().load_sound(file);
    if (!sound)
    {
        ember::core::log_error("the sound {} cannot be loaded", file);
        return;
    }
    audio->play_sound(*sound);
}

} // namespace game
