// Plants that Pablo can break: grass, sprouts and bamboo.
//
// A decoration whose sprite sheet also has an animation "<name>_cut" is a plant (see
// `Plant` in game.level). The hammer and the shots of the gun cut it down to that picture, and the
// rest flies off in pieces: lengths of bamboo, leaves, blades of grass and glowing buds. The pieces
// bounce off the solids of the room and stay where they come to rest, and another blow throws them
// up again. The plants are whole again when Pablo enters the room the next time.
export module game.plants;

import ember.common;
import ember.ecs;
import game.player;
import std;

export namespace game
{

/// A piece of a broken plant.
struct Debris
{
    ember::Vec2 velocity{};
    /// Turns in radians per second.
    float spin = 0.0f;
    /// Half of its thickness: how far its center is from the ground it lies on.
    float radius = 4.0f;
    /// Whether it floats down, swaying, such as a leaf.
    bool is_light = false;
    bool is_resting = false;
    /// Seconds since it was thrown.
    float age = 0.0f;
};

/// Breaks the plants that the hammer reaches and throws up the pieces that lie there.
/// `Stage::FixedUpdate`, after `move_player`.
void break_plants(ember::ecs::World& world);

/// Breaks the plants that a blow reaches and throws up the pieces that lie there.
/// @param origin_x Where the blow comes from; everything flies away from it.
void strike_plants(ember::ecs::World& world, const StrikeReach& reach, float origin_x);
/// Breaks only the plants without stalks of bamboo, such as grass.
void cut_grass(ember::ecs::World& world, const StrikeReach& reach, float origin_x);
/// Where a line first meets bamboo that still stands, or nothing.
std::optional<ember::Vec2> find_bamboo(const ember::ecs::World& world, ember::Vec2 from,
                                       ember::Vec2 to);

/// Moves the pieces. `Stage::Update`.
void move_debris(ember::ecs::World& world);

} // namespace game
