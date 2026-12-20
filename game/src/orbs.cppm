// The glowing orbs that Pablo's gun fires. An orb flies straight, leaves a thick trail of
// sparks and bursts into a shower of them where it hits something or when it has flown far
// enough. Bamboo stops it as well and breaks, with all plants around the burst, and grass is
// shorn where an orb flies close over it. Orbs are drawn as shapes; the sparks are particles.
export module game.orbs;

import ember.common;
import ember.ecs;

export namespace game
{

/// Published when a shot hits a collider.
struct OrbStruck
{
    /// Entity whose collider was hit.
    ember::ecs::Entity target{};
    /// Where it was hit, in world units.
    ember::Vec2 point{};
};

/// Starts an orb for every shot published in the last frame (`GunFired`). A shot whose barrel
/// is in a wall bursts at once, and one fired in the middle of plants breaks them. `Stage::Update`.
void fire_orbs(ember::ecs::World& world);
/// Moves the orbs, bursts those that hit something or have flown far enough, and removes
/// them and their bursts when their sparks have faded. `Stage::Update`, after `fire_orbs`
/// and before the particle plugin's systems.
void fly_orbs(ember::ecs::World& world);
/// Draws the orbs in flight and the flash of a burst. `Stage::PostUpdate`.
void draw_orbs(ember::ecs::World& world);

} // namespace game
