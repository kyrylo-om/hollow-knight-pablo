// The scene behind the title screen: a painting of the grove with Pablo on a cliff on the
// left and the name of the game on the right. It covers the whole window, so the room of the
// game stays hidden until the game starts.
//
// The art comes from the sprite sheet "title" (tools/art/generate_title.py). Moving parts are
// functions of the time and need no state: mist drifts across the grove and spores rise from
// the floor. Deep in the mist on the right stands a dark figure with long ears, half hidden,
// whose eye glints red now and then.
export module game.title;

import ember.ecs;

export namespace game
{

/// Draws the title scene while the title screen is shown. `Stage::Render`, after the world
/// and the particles, before `draw_menu`.
void draw_title_scene(ember::ecs::World& world);

} // namespace game
