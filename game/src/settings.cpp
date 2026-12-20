module game.settings;

import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import std;

namespace game
{
namespace
{

std::filesystem::path config_folder()
{
    if (const char* config = std::getenv("XDG_CONFIG_HOME"); config != nullptr && *config != '\0')
    {
        return config;
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0')
    {
        return std::filesystem::path{home} / ".config";
    }
    return {};
}

} // namespace

std::filesystem::path settings_path()
{
    const std::filesystem::path folder = config_folder();
    return folder.empty() ? folder : folder / "pablo" / "settings.json";
}

Settings load_settings()
{
    const std::filesystem::path path = settings_path();
    std::ifstream file{path};
    if (path.empty() || !file)
    {
        return {};
    }
    const std::string text{std::istreambuf_iterator<char>{file}, {}};
    std::expected<Settings, ember::JsonError> settings = ember::Json::parse(text).and_then(
        [](const ember::Json& json) { return ember::from_json<Settings>(json); });
    if (!settings)
    {
        ember::core::log_error("{}: {}: {}", path.string(), settings.error().path,
                               settings.error().message);
        return {};
    }
    settings->volume = std::clamp(settings->volume, 0.0f, 1.0f);
    return *settings;
}

void save_settings(const Settings& settings)
{
    const std::filesystem::path path = settings_path();
    if (path.empty())
    {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream file{path};
    if (error || !file)
    {
        ember::core::log_error("the settings cannot be written to {}", path.string());
        return;
    }
    file << ember::to_json(settings).dump() << '\n';
}

void apply_settings(ember::ecs::World& world)
{
    const Settings& settings = world.resource<Settings>();
    auto& window = world.resource<ember::platform::Window>();
    if (window.is_fullscreen() != settings.is_fullscreen)
    {
        window.set_fullscreen(settings.is_fullscreen);
    }
    // Without a sound device the game runs silently and there is no Audio
    if (auto* audio = world.try_resource<ember::platform::Audio>())
    {
        audio->set_master_volume(settings.volume);
    }
}

} // namespace game
