// Entry point: opens the game window and runs the main loop until the window is closed or
// Escape is pressed.

import ember.core;
import ember.ecs;
import ember.platform;
import ember.render;
import std;

namespace
{

using ember::core::Stage;
using ember::ecs::World;
using ember::platform::Input;
using ember::platform::Key;

void bind_keys(World& world)
{
    world.resource<Input>().bind("quit", Key::Escape);
}

void handle_quit(World& world)
{
    if (world.resource<Input>().is_action_pressed("quit"))
    {
        world.resource<ember::core::EventBus>().publish(ember::core::ExitRequested{});
    }
}

} // namespace

int main()
{
    ember::core::Application app;
    app.add_plugin(ember::platform::PlatformPlugin{
        .settings = {.window = {.title = "Pablo"}, .clear_color = {20, 20, 28, 255}}});
    // Without a window there is nothing to play on; the plugin has already logged the reason.
    if (!app.is_running())
    {
        return 1;
    }
    app.add_plugin(ember::render::RenderPlugin{});

    app.add_system(Stage::Startup, "bind_keys", bind_keys);
    app.add_system(Stage::Update, "handle_quit", handle_quit);

    app.run();
    return 0;
}
