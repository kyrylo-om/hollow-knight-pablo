// Petrovych, the hare with a club who waits in the arena: the boss of the game.
//
// He sleeps until the gates shut behind Pablo. At first he hops about and leaps at him with his
// club. When half of his health is gone he flies into a rage: he roars until cabbages fall from
// the ceiling, smashes the ground so that a wave runs along it, whirls across the arena, claws
// at whoever stands too close and throws thorny cabbages. When he dies the gates open, and he
// does not come back. If Pablo dies, the fight starts over.
//
// His numbers are in assets/config/petrovych.json and can be tuned while the game runs. What he
// does follows the frames of his animations: the blow of an attack comes with the frame that
// shows it.
export module game.petrovych;

import ember.common;
import ember.ecs;
import std;

export namespace game
{

/// How strong Petrovych is, in world units (pixels) and seconds. Read from
/// assets/config/petrovych.json; values missing in the file keep these defaults.
struct PetrovychTuning
{
    int health = 100;
    /// He flies into a rage when this part of his health is left.
    float rage_part = 0.5f;
    /// Damage in the rage that makes him stagger, which interrupts him.
    int stagger_damage = 26;
    /// Damage of Pablo's attacks: a swing, a spin, a whirl and a shot.
    int swing_damage = 4;
    int spin_damage = 3;
    int whirl_damage = 9;
    int shot_damage = 10;
    /// Pause between two attacks, before and in the rage.
    float rest_time = 0.75f;
    float rage_rest_time = 0.5f;
    /// The longest hop and the longest leap.
    float hop_distance = 240.0f;
    float leap_distance = 780.0f;
    /// Speed of the wave that a smash sends along the ground.
    float wave_speed = 640.0f;
    /// How far he whirls across the arena.
    float swing_distance = 430.0f;
    /// How many cabbages fall when he roars, and the least time between two roars.
    int cabbage_count = 6;
    float rain_wait = 11.0f;
};

/// What Petrovych is doing.
enum class PetrovychAct
{
    /// Before the gates shut.
    Waiting,
    /// Between two attacks.
    Resting,
    Hopping,
    /// A leap that ends with a blow of the club.
    Leaping,
    /// One blow that sends a wave along the ground.
    Slamming,
    /// Two blows with a step between them.
    DoubleSlamming,
    /// Whirls the club around him and rushes forward.
    Swinging,
    Throwing,
    Clawing,
    /// Calls the cabbages down; also how the rage starts.
    Roaring,
    /// Open to attacks after much damage.
    Staggering,
    Dying,
    /// A heap of ash.
    Dead,
};

/// The boss. On his body, whose position is between his feet; the picture is a separate entity.
struct Petrovych
{
    ember::ecs::Entity sprite{};
    /// The emitter of the dust of his blows.
    ember::ecs::Entity dust{};
    PetrovychAct act = PetrovychAct::Waiting;
    /// Seconds since he started what he is doing.
    float time = 0.0f;
    /// How long a rest is.
    float length = 0.0f;
    /// Blows, steps or cabbages of this act that are done.
    int done = 0;
    int health = 0;
    bool is_raging = false;
    bool is_facing_left = true;
    /// Where a jump starts and ends, and how long it lasts.
    float from_x = 0.0f;
    float to_x = 0.0f;
    float flight = 0.0f;
    /// Damage since he last staggered.
    int damage = 0;
    /// Seconds he is still shown red after a hit.
    float flash_left = 0.0f;
    /// Seconds until he may roar again.
    float rain_left = 0.0f;
    /// What he did last, so that he does not do the same again and again.
    PetrovychAct last = PetrovychAct::Waiting;
    /// Whether the blow that Pablo strikes now has already hit him, and how much time was left
    /// of it in the last step.
    bool is_struck = false;
    float blow_left = 0.0f;
};

/// A cabbage in the air: one that falls from the ceiling or a thorny one that he has thrown.
struct Cabbage
{
    ember::ecs::Entity sprite{};
    ember::Vec2 velocity{};
    /// Seconds until it starts to fall.
    float wait = 0.0f;
    /// How often it still bounces off the ground before it bursts.
    int bounces = 0;
};

/// A wave of broken ground that runs along the floor.
struct GroundWave
{
    float direction = 1.0f;
    /// How far it has run since it last threw up stones.
    float since_stones = 0.0f;
};

/// Reads assets/config/petrovych.json again whenever the asset files change.
/// `Stage::PreUpdate`.
void load_petrovych_tuning(ember::ecs::World& world);
/// Returns the tuning read by `load_petrovych_tuning`, which must have run.
const PetrovychTuning& petrovych_tuning(const ember::ecs::World& world);
/// Creates Petrovych in a room whose level file has a place for him, moves him and everything he
/// throws, hurts Pablo and takes the blows of the hammer. `Stage::FixedUpdate`, after `run_arena`
/// and before the physics plugin.
void run_petrovych(ember::ecs::World& world);
/// Takes the damage of the shots that hit him, and bursts the cabbages that were shot.
/// `Stage::Update`.
void shoot_petrovych(ember::ecs::World& world);

} // namespace game
