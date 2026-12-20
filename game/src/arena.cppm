// The arena of a room: an area whose gates shut behind Pablo when he walks into it.
//
// The level file says where the arena and its gates are, and the level builds the gates open,
// sunk into the ground. The gates are kinematic bodies, so they push Pablo aside instead of
// closing through him.
export module game.arena;

import ember.ecs;

export namespace game
{

/// What an arena is doing.
enum class ArenaPhase
{
    /// The gates are open and shut when Pablo walks in.
    Waiting,
    /// The gates are shut and the camera stays inside.
    Locked,
    /// The gates are open and stay so until Pablo enters the room again.
    Cleared,
};

/// State of the arena in the current room. A world resource, inserted by `run_arena`.
struct ArenaState
{
    ArenaPhase phase = ArenaPhase::Waiting;
    /// Seconds since the gates shut.
    float locked_time = 0.0f;
    /// `Level::visit` the state belongs to.
    int visit = 0;
};

/// Opens the gates of a locked arena for good. Nothing happens if it is not locked.
void clear_arena(ember::ecs::World& world);

/// Shuts the gates when Pablo is inside the arena, opens them again when he appears outside it
/// after dying, and moves them. `Stage::FixedUpdate`, after `move_player` and before the
/// physics plugin.
void run_arena(ember::ecs::World& world);

} // namespace game
