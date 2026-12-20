// The way from one room to the next.
//
// When Pablo walks into an exit he goes on by himself, and stalks of bamboo shoot across the
// screen one after another, from below and from above, until they cover it. Behind them the
// other room is built. Then the stalks go on the way they came and open the view, while he
// walks in. Everything moves in the direction in which he walks.
export module game.transition;

import ember.ecs;
import game.level;

export namespace game
{

/// What the stalks are doing.
enum class TransitionPhase
{
    /// There are none.
    Idle,
    /// They cover the old room.
    Closing,
    /// They uncover the new one.
    Opening,
};

/// State of the transition. A world resource, inserted by `run_transition`.
struct Transition
{
    TransitionPhase phase = TransitionPhase::Idle;
    /// Seconds since the phase started.
    float time = 0.0f;
    /// 1 when Pablo walks to the right, -1 to the left.
    float direction = 1.0f;
    /// Whether he has walked in, which gives the control back before the last stalks are gone.
    bool has_arrived = false;
    /// The exit he leaves through, then the one he comes in through.
    Exit exit{};
};

/// Starts the transition when Pablo walks into an exit, walks him out and in, and changes the
/// room while the screen is covered. `Stage::PreUpdate`, after `read_player_input`.
void run_transition(ember::ecs::World& world);

/// Draws the stalks and the leaves that fly with them. `Stage::Render`, after the particles.
void draw_transition(ember::ecs::World& world);

} // namespace game
