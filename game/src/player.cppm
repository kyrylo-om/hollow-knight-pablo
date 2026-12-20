// Pablo, the character the player controls: walking, jumping, dashing, swinging
// his hammer, spinning with it in the air, charging a whirl of it on the ground, shooting his
// gun, healing with the soul that his blows gather, getting hurt and dying.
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
    /// Speed and length of a dash. Gravity does not act on him while he dashes.
    float dash_speed = 820.0f;
    float dash_time = 0.25f;
    /// Time from the end of a dash until the next one can start.
    float dash_cooldown = 0.35f;
    /// Length of a hammer swing; the same as the "attack" animation.
    float attack_time = 0.72f;
    /// Factor of the walking speed during a swing on the ground, because the hammer is heavy.
    float attack_move_factor = 0.25f;
    /// A dash or swing pressed this long before it is possible happens as soon as it is.
    float action_buffer_time = 0.12f;
    /// Length of a spin, the swing in the air; it starts again with every bounce.
    float spin_time = 0.5f;
    /// How high a bounce off something he touches while spinning throws him, to the feet.
    float spin_bounce_height = 170.0f;
    /// Speed at which a bounce off a wall throws him away from it, so he cannot climb it.
    float spin_recoil_speed = 320.0f;
    /// How long the attack key must be held on the ground to charge a whirl.
    float charge_time = 0.5f;
    /// Length of a whirl, the charged attack: the hammer swings around him.
    float whirl_time = 0.8f;
    /// Factor of the walking speed during a whirl.
    float whirl_move_factor = 0.5f;
    /// How long taking the gun off his back and putting it back take; the same as the
    /// "gun_draw" and "gun_away" animations.
    float gun_draw_time = 0.25f;
    float gun_away_time = 0.2f;
    /// Least time between two shots: every press of the attack key is a shot, up to this
    /// rate.
    float shot_cooldown = 0.07f;
    /// How long he keeps the gun out after a shot of the soul key before he puts it away; a
    /// press meanwhile fires again.
    float quick_shot_time = 0.35f;
    /// Soul: the most he can hold, what every blow of the hammer on an enemy gives, and what a
    /// shot and a healing cost.
    float soul_max = 99.0f;
    float soul_per_hit = 11.0f;
    float shot_cost = 33.0f;
    float heal_cost = 33.0f;
    /// How long the heal key must be held to get one health back.
    float heal_time = 0.9f;
    /// Hits he survives, plus one.
    int max_health = 3;
    /// How long a hit takes the control away, and the speed at which it throws him back and up.
    float hurt_time = 0.4f;
    float hurt_speed = 260.0f;
    float hurt_lift = 420.0f;
    /// Time after a hit in which nothing can hurt him again.
    float safe_time = 1.3f;
    /// Time from his death until he appears at the start again; the same as the "death"
    /// animation.
    float death_time = 1.9f;
};

/// Published when the hammer hits a surface, at most once per swing.
struct HammerStruck
{
    /// Entity whose collider was hit.
    ember::ecs::Entity target{};
    /// Where it was hit, in world units.
    ember::Vec2 point{};
    /// Unit vector pointing out of the surface at `point`.
    ember::Vec2 normal{};
};

/// Published when Pablo fires his gun, once per shot.
struct GunFired
{
    /// A point inside his body at the height of the barrel: what stands between it and
    /// `muzzle` is hit by the shot at once.
    ember::Vec2 from{};
    /// Where the shot leaves the barrel, in world units.
    ember::Vec2 muzzle{};
    /// Unit vector of the direction it flies in.
    ember::Vec2 direction{};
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
    bool is_attack_held = false;
    bool is_heal_held = false;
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
    /// Seconds a dash press, a swing or shot press and a gun press are still remembered.
    float dash_buffer = 0.0f;
    float attack_buffer = 0.0f;
    float gun_buffer = 0.0f;
    float shoot_buffer = 0.0f;
    /// Seconds left of the dash, the swing, the spin and the whirl in progress; 0 when there is
    /// none.
    float dash_left = 0.0f;
    float attack_left = 0.0f;
    float spin_left = 0.0f;
    float whirl_left = 0.0f;
    /// Seconds the attack key has been held on the ground, charging a whirl; 0 when it is not.
    float charge = 0.0f;
    /// Charged long enough: letting go of the attack key starts a whirl.
    bool is_charged = false;
    /// Seconds until a spin can bounce off something again.
    float bounce_wait = 0.0f;
    /// The gun is in his hands, from when he starts to take it out until he starts to put it
    /// away. Meanwhile he stands still and the attack key fires it.
    bool is_gun_out = false;
    /// Seconds left of taking the gun out and of putting it away; 0 when he does neither.
    float gun_draw_left = 0.0f;
    float gun_away_left = 0.0f;
    /// Seconds until the next shot can be fired.
    float shot_wait = 0.0f;
    /// The gun was taken out by the soul key: it fires as soon as it is out and goes back
    /// `quick_shot_left` seconds after the last shot.
    bool is_quick_shot = false;
    /// A shot of the soul key waits for the gun to come out.
    bool is_shot_pending = false;
    float quick_shot_left = 0.0f;
    /// Soul gathered by hitting enemies, spent on shots and on healing.
    float soul = 0.0f;
    /// Seconds the heal key has been held on the ground with enough soul; 0 when it is not.
    float focus = 0.0f;
    /// Set when he gets a health back, cleared when the effect has started.
    bool has_healed = false;
    /// Seconds until the next dash can start.
    float dash_wait = 0.0f;
    /// One dash per jump: cleared by a dash, set again on the ground.
    bool can_dash = true;
    /// Set when a dash, a swing, a spin or a whirl starts, cleared when its animation has
    /// started.
    bool has_started_dash = false;
    bool has_started_attack = false;
    bool has_started_spin = false;
    bool has_started_whirl = false;
    /// Set when he starts to take the gun out, to put it away and when he fires, cleared when
    /// the animation has started.
    bool has_drawn_gun = false;
    bool has_stowed_gun = false;
    bool has_fired = false;
    /// Whether the swing in progress has hit a surface.
    bool has_struck = false;
    /// Hits left; 0 when he is dead.
    int health = 3;
    /// Seconds left without control after a hit, and until something can hurt him again.
    float hurt_left = 0.0f;
    float safe_left = 0.0f;
    /// Seconds until he appears again after he died.
    float death_left = 0.0f;
    /// Where his feet are when he appears.
    ember::Vec2 spawn{};
    /// Set when he is hit, cleared when the animation has started.
    bool has_been_hurt = false;
};

/// Size of Pablo's collider. The body's position is its center; his feet are at the bottom.
inline constexpr ember::Vec2 player_size{30.0f, 92.0f};
/// Collision layer of enemies and what they throw. Their colliders take only this layer as their
/// mask: then nothing pushes them, but the rays of shots still find them, because a ray hits only
/// colliders whose mask is not empty. Pablo's own rays leave this layer out.
inline constexpr std::uint32_t enemy_layer = 2;
/// While he spins, everything within this distance of the center of his collider is hit: the
/// ball of the "spin" frames, which reaches a little below his feet.
inline constexpr float spin_radius = 58.0f;

/// Whether he spins, the swing in the air, which bounces him off what it hits.
bool is_spinning(const Player& player);

/// Whether he holds the gun: takes it out, aims, fires or puts it away. He stands still then.
bool is_holding_gun(const Player& player);

/// Gives Pablo the soul of one blow of the hammer on an enemy.
void gain_soul(ember::ecs::World& world, ember::ecs::Entity player);

/// Creates Pablo standing at `feet`. Returns the physics body, which has the `Player`.
ember::ecs::Entity spawn_player(ember::ecs::World& world, ember::Vec2 feet);

/// Puts Pablo at `feet` at once, without the speed and the actions he had. He appears there
/// again when he dies.
void place_player(ember::ecs::World& world, ember::ecs::Entity player, ember::Vec2 feet);

/// Binds the keys of the actions that Pablo uses.
void bind_player_keys(ember::platform::Input& input);

/// Reads assets/config/pablo.json again whenever the asset files change. `Stage::PreUpdate`.
void load_movement_tuning(ember::ecs::World& world);
/// Returns the tuning read by `load_movement_tuning`, which must have run.
const MovementTuning& movement_tuning(const ember::ecs::World& world);
/// Loads the gun's sounds again whenever the asset files change. `Stage::PreUpdate`.
void load_gun_sounds(ember::ecs::World& world);
/// Reads the keys into `Player`. `Stage::PreUpdate`.
void read_player_input(ember::ecs::World& world);
/// Walks, jumps, falls, dashes, swings the hammer, takes the gun out and puts it away, and
/// fires it, publishing `GunFired`.
/// `Stage::FixedUpdate`, before the physics plugin.
void move_player(ember::ecs::World& world);
/// Takes one health from Pablo and throws him away from `source`, a point in world units.
/// Nothing happens while he is dead or still safe after the last hit.
void hurt_player(ember::ecs::World& world, ember::ecs::Entity player, ember::Vec2 source);
/// Bounces a spinning Pablo off something that his spin hits, like a pogo: throws him up,
/// away from a wall, starts the spin again, gives him his dash back and publishes
/// `HammerStruck`. Nothing happens if he does not spin, moves away from the surface or has
/// just bounced.
/// @param target Entity hit, or a default entity for something that has none, such as thorns.
/// @param point Where it was hit, in world units.
/// @param normal Unit vector pointing out of the surface at `point`.
void bounce_off(ember::ecs::World& world, ember::ecs::Entity player, ember::ecs::Entity target,
                ember::Vec2 point, ember::Vec2 normal);
/// Finds what the hammer hits during a swing and publishes `HammerStruck`, and bounces him off
/// what a spin hits. `Stage::FixedUpdate`, after `move_player`.
void strike_with_hammer(ember::ecs::World& world);
/// What a blow hits: everything within `radius` of the line between two
/// points, in world units.
struct StrikeReach
{
    ember::Vec2 from{};
    ember::Vec2 to{};
    float radius = 0.0f;
};
/// Whether a blow hits a rectangle in world units. The distance is measured from the point of its
/// line that is closest to the center of the rectangle.
bool reaches(const StrikeReach& reach, const ember::Rect& rect);
/// Where the hammer of Pablo hits in this fixed step, during a swing, a spin or a whirl; empty
/// otherwise. A swing gives several reaches: in one step the hammer sweeps an arc from where it
/// was at the last step. Surfaces are found by `strike_with_hammer`; this is for things without
/// a collider. `Stage::FixedUpdate`.
std::vector<StrikeReach> hammer_reaches(const ember::ecs::World& world, ember::ecs::Entity player);
/// Chooses the animation that fits what he does. `Stage::Update`.
void choose_player_animation(ember::ecs::World& world);

} // namespace game
