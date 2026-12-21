// Health on the screen: in the top-left corner the vessel of Pablo's soul, with his masks under
// the stroke that reaches from it, and while Petrovych fights, his name over a bar of his health
// at the bottom. A lost mask cracks and falls apart, and the bar of the boss leaves a pale trail
// that follows a blow a moment later. When the gates of the arena shut and the fight starts, the
// title of Petrovych appears in the bottom-right corner for a few seconds. Debug builds also write
// the health of every enemy above it.
export module game.hud;

import ember.ecs;

export namespace game
{

/// Follows the health of Pablo and of the boss, so that a change shows as a flash or a trail,
/// and starts the title of the boss.
/// `Stage::PostUpdate`.
void track_health(ember::ecs::World& world);

/// Draws the masks, the bar and the title of the boss over the world. `Stage::Render`, after the
/// world and before the stalks between two rooms and the menu.
void draw_hud(ember::ecs::World& world);

} // namespace game
