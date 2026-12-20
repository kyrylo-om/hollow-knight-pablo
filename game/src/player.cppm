// Pablo, the character the player controls: walking and jumping.
//
// The keys are read once per frame into `Player`; the movement runs in the fixed physics
// step, so it behaves the same at any frame rate. Physics only resolves collisions: Pablo's
// body ignores the world's gravity, and the movement sets his velocity itself, with its own
// gravity, from the numbers in assets/config/pablo.json.
export module game.player;

import ember.common;
import ember.ecs;
import ember.platform;
import std;

export namespace game
{

/// How Pablo moves, in world units (pixels) and seconds. Read from assets/config/pablo.json,
/// so it can be tuned while the game runs; values missing in the file keep these defaults.
struct MovementTuning
{
    /// Top walking speed.
    float run_speed = 300.0f;
    /// How fast he speeds up and slows down on the ground and in the air.
    float ground_acceleration = 3200.0f;
    float ground_deceleration = 4200.0f;
    float air_acceleration = 2600.0f;
    float air_deceleration = 1800.0f;
    /// Height of a full jump, to the feet.
    float jump_height = 210.0f;
    /// Gravity while rising and while falling. More gravity on the way down makes jumps
    /// feel weighty rather than floaty.
    float rise_gravity = 2600.0f;
    float fall_gravity = 3800.0f;
    /// Gravity factor while rising with the jump key released, so a tap is a short hop.
    float jump_cut_factor = 3.0f;
    /// Gravity factor near the top of a held jump, for a moment of hang time.
    float apex_factor = 0.55f;
    /// Vertical speed below which he counts as near the top.
    float apex_speed = 70.0f;
    float max_fall_speed = 950.0f;
    /// A jump still works this long after walking off a ledge.
    float coyote_time = 0.09f;
    /// A jump pressed this long before landing happens on landing.
    float jump_buffer_time = 0.12f;
};

/// The character the player controls. On the physics body; the picture is a separate
/// entity, `sprite`.
struct Player
{
    /// Entity that draws him.
    ember::ecs::Entity sprite{};
    /// From the keys: -1 left, 1 right, 0 neither.
    float move = 0.0f;
    bool is_jump_held = false;
    bool is_facing_left = false;
    /// Seconds a jump press is still remembered.
    float jump_buffer = 0.0f;
    /// Seconds a jump still works after leaving the ground.
    float coyote = 0.0f;
    bool is_grounded = false;
    /// Rising from a jump, so releasing the key cuts it short.
    bool is_jumping = false;
    /// Set when he lands, cleared when the animation has reacted to it.
    bool has_landed = false;
};

/// Size of Pablo's collider. The body's position is its center; his feet are at the bottom.
inline constexpr ember::Vec2 player_size{30.0f, 92.0f};

/// Creates Pablo standing at `feet`. Returns the physics body, which has the `Player`.
ember::ecs::Entity spawn_player(ember::ecs::World& world, ember::Vec2 feet);

/// Binds the keys of the actions that Pablo uses.
void bind_player_keys(ember::platform::Input& input);

/// Reads assets/config/pablo.json again whenever the asset files change. `Stage::PreUpdate`.
void load_movement_tuning(ember::ecs::World& world);
/// Reads the keys into `Player`. `Stage::PreUpdate`.
void read_player_input(ember::ecs::World& world);
/// Walks, jumps and falls. `Stage::FixedUpdate`, before the physics plugin.
void move_player(ember::ecs::World& world);
/// Chooses the animation that fits what he does. `Stage::Update`.
void choose_player_animation(ember::ecs::World& world);

} // namespace game
