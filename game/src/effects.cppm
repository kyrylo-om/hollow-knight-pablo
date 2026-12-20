// Short animations that play once at a place in the world, such as the sparks where the hammer
// hits a surface. They belong to the surface rather than to Pablo, so they stay where they
// started and a swing that hits nothing shows none. Also the particles that Pablo leaves
// behind when he dashes and those of charging a whirl.
export module game.effects;

import ember.common;
import ember.ecs;

export namespace game
{

/// An effect that is playing. Its entity also has an `Animator`, whose animation must not
/// loop: the entity is destroyed when it ends.
struct Effect
{
    /// Where the pivot of the frames is, in world units.
    ember::Vec2 point{};
};

/// Starts the effects of the hammer hits published in the last frame. `Stage::Update`.
void spawn_hammer_effects(ember::ecs::World& world);
/// Gives every `Player` a trail of particles that he leaves behind while he dashes, with a
/// puff where the dash starts. `Stage::Update`, before the particle plugin's systems.
void trail_dashes(ember::ecs::World& world);
/// Gives every `Player` particles that fly into him while he charges a whirl, and faint ones
/// that he gives off while he holds the charge. `Stage::Update`, before the particle plugin's
/// systems.
void gather_charges(ember::ecs::World& world);
/// Puts effects at their places and removes finished ones. `Stage::PostUpdate`, after
/// `animate_sprites`.
void place_effects(ember::ecs::World& world);

} // namespace game
