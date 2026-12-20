module game.player;

import ember.assets;
import ember.common;
import ember.core;
import ember.debug;
import ember.ecs;
import ember.physics;
import ember.platform;
import ember.render;
import game.assets;
import game.hitboxes;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::Velocity;
using ember::ecs::World;

constexpr std::string_view tuning_file = "config/pablo.json";

/// Distance below the feet within which ground counts as under him. The physics keeps
/// resting bodies a hair apart, so this is a little more than zero.
constexpr float ground_probe = 3.0f;
/// The ground rays start this far inside the collider, so they never start in the ground.
constexpr float probe_start = 8.0f;
/// The rays run this far in from the sides, so a wall next to him is not ground.
constexpr float probe_inset = 3.0f;
/// Upward speed above which he is rising, not resting. The solver can leave a tiny speed.
constexpr float rising_speed = 1.0f;
/// Horizontal speed below which he counts as standing, for the animation.
constexpr float standing_speed = 30.0f;
/// Downward speed from which the looping "fall" animation follows the "jump" one.
constexpr float falling_speed = 700.0f;
/// The part of the "jump" animation, from 0 to 1, that shows the top of the jump.
constexpr float jump_top = 0.6f;
/// How often he blinks in a second while nothing can hurt him.
constexpr float blink_rate = 9.0f;

/// The hammer head at a moment of the swing, relative to his feet when he faces right. The
/// numbers are measured from the frames of the "attack" animation.
struct HammerPose
{
    /// Part of the swing that has passed, from 0 to 1.
    float time = 0.0f;
    Vec2 center{};
    /// The far side of the head, away from the grip.
    Vec2 outside{};
    /// Just past the face that the head moves with.
    Vec2 front{};
};
// From above his head down to the ground in front of him
constexpr std::array hammer_path{
    HammerPose{0.343f, {23.0f, -163.0f}, {27.0f, -180.0f}, {55.0f, -155.0f}},
    HammerPose{0.360f, {73.0f, -142.0f}, {82.0f, -158.0f}, {104.0f, -124.0f}},
    HammerPose{0.385f, {97.0f, -86.0f}, {115.0f, -92.0f}, {109.0f, -51.0f}},
    HammerPose{0.400f, {100.0f, -32.0f}, {118.0f, -30.0f}, {100.0f, 5.0f}},
};
/// Surfaces are struck from this part of the swing on: above his head the hammer would stop at
/// a low ceiling before it comes down.
constexpr float surface_start = 0.36f;
/// Until this part of the swing the hammer is held down and hits the ground if he lands.
constexpr float strike_end = 0.6f;
/// In one fixed step the head of the hammer sweeps a wide arc, so the reaches of a step follow
/// it at most this part of the swing apart.
constexpr float sweep_spacing = 0.005f;
/// How far the hammer reaches around its shaft.
constexpr float hammer_radius = 24.0f;
/// The whirl, measured from the "whirl" frames: the hammer goes this far to both sides of the
/// center of his collider, and reaches this far around that line.
constexpr float whirl_reach = 72.0f;
constexpr float whirl_radius = 42.0f;
/// Where the arms start, relative to his feet.
constexpr Vec2 shoulder{0.0f, -66.0f};

/// Rays from the center of his collider find what a spin hits, spread from straight ahead
/// through straight down to straight behind. None go up: a ceiling has nothing to throw him
/// up from.
constexpr int spin_ray_count = 9;
/// Time after a bounce in which he does not bounce again, so that one touch is one bounce.
constexpr float bounce_pause = 0.1f;
/// The animation that ends a spin; it plays for its own length at the end of `spin_left`.
constexpr std::string_view spin_end = "spin_end";

/// Where a shot leaves the barrel, relative to his feet when he faces right. Measured from the
/// frame of the "gun_idle" animation.
constexpr Vec2 muzzle{111.0f, -79.0f};

/// Played when he takes the gun out or puts it away, and with every shot.
constexpr std::string_view gun_draw_sound = "sounds/draw.mp3";
constexpr std::string_view gun_shoot_sound = "sounds/shoot.mp3";
/// Played when something hurts him.
constexpr std::string_view hurt_sound = "sounds/damage_taken.mp3";
/// Played when a swing of the hammer hits the ground or a wall; the bounces of a spin are
/// silent.
constexpr std::string_view strike_sound = "sounds/hammer_impact.mp3";
/// Copies of each sound that can ring at once. A shot rings longer than the cooldown, so it
/// needs more of them than taking the gun out and putting it away.
constexpr int draw_voice_count = 3;
constexpr int shoot_voice_count = 10;

/// Copies of one sound, played in turn. The engine restarts a sound that is played again
/// while it rings, so each play takes the next copy and lets the ones before it ring out.
struct SoundVoices
{
    std::vector<ember::Handle<ember::Sound>> voices;
    std::size_t next = 0;
};

/// The gun's sounds and the asset version they were loaded from.
struct GunSounds
{
    SoundVoices draw;
    SoundVoices shoot;
    int version = -1;
};

/// The tuning in use and the asset version it was read from.
struct LoadedTuning
{
    MovementTuning tuning{};
    int version = -1;
};

const MovementTuning& tuning(const World& world)
{
    return world.resource<LoadedTuning>().tuning;
}

// While the debug console has the keyboard, typing must not move Pablo.
bool is_typing(const World& world)
{
    const auto* overlay = world.try_resource<ember::debug::DebugOverlay>();
    return overlay != nullptr && overlay->is_console_focused();
}

float approach(float value, float target, float step)
{
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

HammerPose hammer_at(float time)
{
    const auto next = std::ranges::find_if(hammer_path, [time](const HammerPose& pose)
                                           { return pose.time >= time; });
    if (next == hammer_path.end())
    {
        return hammer_path.back();
    }
    if (next == hammer_path.begin())
    {
        return hammer_path.front();
    }
    const HammerPose& before = *std::prev(next);
    const float part = (time - before.time) / (next->time - before.time);
    const auto mix = [part](Vec2 from, Vec2 to) { return from + (to - from) * part; };
    return {.time = time,
            .center = mix(before.center, next->center),
            .outside = mix(before.outside, next->outside),
            .front = mix(before.front, next->front)};
}

void move_to(World& world, Entity entity, Vec2 feet)
{
    const Vec2 center = feet - Vec2{0.0f, player_size.y / 2.0f};
    world.get<Transform>(entity).position = center;
    world.get<Velocity>(entity).value = {};
    // Both, or he would be drawn sliding from where he was
    world.get<Interpolated>(entity) = {.previous = center, .current = center};
}

void respawn(World& world, Entity entity, Player& player, const MovementTuning& t)
{
    move_to(world, entity, player.spawn);
    player = {.sprite = player.sprite, .health = t.max_health, .safe_left = t.safe_time,
              .spawn = player.spawn};
}

// Two short rays down from near the sides of his feet. The rays start inside his own
// collider, which raycasts skip, and only surfaces that face up count as ground.
bool is_on_ground(const World& world, Vec2 position)
{
    const float feet = position.y + player_size.y / 2.0f;
    const float side = player_size.x / 2.0f - probe_inset;
    for (const float x : {position.x - side, position.x + side})
    {
        const auto hit = ember::physics::raycast(world, {x, feet - probe_start},
                                                 {x, feet + ground_probe}, ~enemy_layer);
        if (hit && hit->normal.y < -0.5f)
        {
            return true;
        }
    }
    return false;
}

// The gun goes back at once when he jumps, dashes, is hit or leaves the ground, so it never
// keeps him from getting out of the way.
void drop_gun(Player& player)
{
    player.is_gun_out = false;
    player.gun_draw_left = 0.0f;
    player.gun_away_left = 0.0f;
    player.is_quick_shot = false;
    player.is_shot_pending = false;
}

// Starts a dash or a swing if its key was pressed and it is possible now. A dash cuts a swing
// short, so he can always get out of the way.
void start_actions(Player& player, const MovementTuning& t)
{
    if (player.dash_buffer > 0.0f && player.can_dash && player.dash_left <= 0.0f &&
        player.dash_wait <= 0.0f)
    {
        // A swing kept him from turning, so the dash goes where the keys point now
        if (player.move != 0.0f)
        {
            player.is_facing_left = player.move < 0.0f;
        }
        player.dash_buffer = 0.0f;
        player.dash_left = t.dash_time;
        player.dash_wait = t.dash_time + t.dash_cooldown;
        player.can_dash = false;
        player.has_started_dash = true;
        player.attack_left = 0.0f;
        player.spin_left = 0.0f;
        player.whirl_left = 0.0f;
        player.is_jumping = false;
        drop_gun(player);
    }
    // With the gun in his hands the attack key fires it instead (see use_gun)
    if (player.attack_buffer > 0.0f && player.attack_left <= 0.0f && player.dash_left <= 0.0f &&
        player.spin_left <= 0.0f && player.whirl_left <= 0.0f && !is_holding_gun(player))
    {
        player.attack_buffer = 0.0f;
        // In the air the swing is a spin, which bounces him off what it hits
        if (player.is_grounded)
        {
            player.attack_left = t.attack_time;
            player.has_struck = false;
            player.has_started_attack = true;
        }
        else
        {
            player.spin_left = t.spin_time;
            player.bounce_wait = 0.0f;
            player.has_started_spin = true;
        }
    }
}

void play_next(World& world, SoundVoices GunSounds::* which)
{
    // Without a sound device there is no Audio, and the game runs silently
    auto* audio = world.try_resource<ember::platform::Audio>();
    auto* sounds = world.try_resource<GunSounds>();
    if (audio == nullptr || sounds == nullptr || (sounds->*which).voices.empty())
    {
        return;
    }
    SoundVoices& sound = sounds->*which;
    audio->play_sound(sound.voices[sound.next]);
    sound.next = (sound.next + 1) % sound.voices.size();
}

void draw_gun(World& world, Player& player, const MovementTuning& t)
{
    player.is_gun_out = true;
    player.gun_draw_left = t.gun_draw_time;
    player.has_drawn_gun = true;
    play_next(world, &GunSounds::draw);
    // A charged whirl is given up for the gun
    player.charge = 0.0f;
    player.is_charged = false;
}

void stow_gun(World& world, Player& player, const MovementTuning& t)
{
    player.is_gun_out = false;
    player.gun_away_left = t.gun_away_time;
    player.has_stowed_gun = true;
    player.is_quick_shot = false;
    player.is_shot_pending = false;
    play_next(world, &GunSounds::draw);
}

// G on the ground takes the gun out and, once it is out, puts it away again. While it is out,
// every press of the attack key fires a shot, as fast as the cooldown allows. D takes it out for
// a single shot and puts it back soon after. Every shot costs soul; without enough the gun stays
// silent.
void use_gun(World& world, Player& player, Vec2 position, const MovementTuning& t)
{
    if (!player.is_grounded)
    {
        // A press in the air is remembered for a moment, so it works on landing
        drop_gun(player);
        return;
    }
    const bool is_busy = player.dash_left > 0.0f || player.attack_left > 0.0f ||
                         player.spin_left > 0.0f || player.whirl_left > 0.0f ||
                         player.gun_draw_left > 0.0f || player.gun_away_left > 0.0f;
    if (player.shoot_buffer > 0.0f && !is_busy && player.soul >= t.shot_cost)
    {
        player.shoot_buffer = 0.0f;
        player.is_shot_pending = true;
        if (!player.is_gun_out)
        {
            draw_gun(world, player, t);
            player.is_quick_shot = true;
            return;
        }
    }
    if (player.gun_buffer > 0.0f && !is_busy)
    {
        player.gun_buffer = 0.0f;
        if (player.is_gun_out)
        {
            stow_gun(world, player, t);
        }
        else
        {
            draw_gun(world, player, t);
        }
        return;
    }
    if (!player.is_gun_out || player.gun_draw_left > 0.0f)
    {
        return;
    }
    const bool is_pressed = player.attack_buffer > 0.0f || player.is_shot_pending;
    if (!is_pressed || player.shot_wait > 0.0f)
    {
        if (player.is_quick_shot && !player.is_shot_pending && player.quick_shot_left <= 0.0f)
        {
            stow_gun(world, player, t);
        }
        return;
    }
    player.attack_buffer = 0.0f;
    player.is_shot_pending = false;
    if (player.soul < t.shot_cost)
    {
        return;
    }
    player.soul -= t.shot_cost;
    player.quick_shot_left = t.quick_shot_time;
    player.shot_wait = t.shot_cooldown;
    player.has_fired = true;
    play_next(world, &GunSounds::shoot);
    const float side = player.is_facing_left ? -1.0f : 1.0f;
    const Vec2 feet = position + Vec2{0.0f, player_size.y / 2.0f};
    world.resource<ember::core::EventBus>().publish(
        GunFired{.from = {position.x, feet.y + muzzle.y},
                 .muzzle = feet + Vec2{side * muzzle.x, muzzle.y},
                 .direction = {side, 0.0f}});
}

// Holding the heal key on the ground, standing still, turns soul into health: one health comes
// back every `heal_time` while there is soul for it. Letting go, moving on or a hit loses what
// was gathered so far.
void focus(Player& player, const MovementTuning& t, float dt)
{
    const bool can_focus = player.is_heal_held && player.is_grounded && player.dash_left <= 0.0f &&
                           player.attack_left <= 0.0f && player.spin_left <= 0.0f &&
                           player.whirl_left <= 0.0f && !is_holding_gun(player) &&
                           player.soul >= t.heal_cost && player.health < t.max_health;
    if (!can_focus)
    {
        player.focus = 0.0f;
        return;
    }
    player.focus += dt;
    if (player.focus >= t.heal_time)
    {
        player.focus = 0.0f;
        player.soul -= t.heal_cost;
        ++player.health;
        player.has_healed = true;
    }
}

// Holding the attack key on the ground charges a whirl, also while the swing that the press
// started goes on. Letting go of it once charged starts the whirl and cuts the swing short.
// Leaving the ground or dashing loses the charge.
void charge_whirl(Player& player, const MovementTuning& t, float dt)
{
    const bool can_charge = player.is_grounded && player.dash_left <= 0.0f &&
                            player.whirl_left <= 0.0f && !is_holding_gun(player);
    if (player.is_attack_held && can_charge)
    {
        player.charge += dt;
        player.is_charged = player.charge >= t.charge_time;
        return;
    }
    if (player.is_charged && can_charge)
    {
        player.whirl_left = t.whirl_time;
        player.has_started_whirl = true;
        player.attack_left = 0.0f;
        player.attack_buffer = 0.0f;
    }
    player.charge = 0.0f;
    player.is_charged = false;
}

// Whether the hammer is in front of him rather than on his shoulder at the end of an animation
bool ends_with_hammer_down(std::string_view animation)
{
    return animation == "idle" || animation == "hurt" || animation == "death" ||
           animation == "land" || animation == "run_stop" ||
           animation == "air_ready" || animation == "whirl" || animation.starts_with("dash") ||
           animation.starts_with("attack") || animation.starts_with("gun");
}

// Taking the gun out, a shot and putting it away play to their end; between them he aims.
void animate_gun(Animator& animator)
{
    const std::string& current = animator.animation;
    const bool is_playing = current == "gun_away" ||
                            ((current == "gun_draw" || current == "gun_fire") &&
                             !animator.is_finished);
    if (!is_playing)
    {
        animator.play("gun_idle");
    }
}

// The pose in the air follows the vertical speed, so it fits the height at any moment, also
// when the jump is cut short or he walks off a ledge.
void animate_air(Animator& animator, float speed, const MovementTuning& t)
{
    const std::string& current = animator.animation;
    const bool is_lifting =
        (current == "jump_start" && speed < 0.0f) || current == "air_ready";
    if (is_lifting && !animator.is_finished)
    {
        return;
    }
    if (!is_lifting && ends_with_hammer_down(current))
    {
        // The hammer goes to the shoulder first, or it would jump there in one frame
        animator.play(speed < 0.0f ? "jump_start" : "air_ready");
        return;
    }
    if (speed >= falling_speed)
    {
        animator.play("fall");
        return;
    }
    animator.play("jump");
    const float take_off_speed = std::sqrt(2.0f * t.rise_gravity * t.jump_height);
    animator.progress =
        speed < 0.0f ? jump_top * std::max(0.0f, 1.0f + speed / take_off_speed)
                     : jump_top + (1.0f - jump_top) * speed / falling_speed;
}

// Seconds that an animation of the animator's sprite sheet lasts, or 0 if there is none.
float animation_length(const World& world, const Animator& animator, std::string_view name)
{
    const auto* atlases = world.try_resource<SpriteAtlases>();
    const SpriteAtlas* atlas = atlases != nullptr ? atlases->find(animator.atlas) : nullptr;
    const AtlasAnimation* animation =
        atlas != nullptr ? atlas->find_animation(name) : nullptr;
    return animation != nullptr
               ? std::ranges::fold_left(animation->durations, 0.0f, std::plus{}) / animator.speed
               : 0.0f;
}

// He winds up, spins in a ball for as long as the spin lasts, and unrolls at its end. A bounce
// starts the spin again, so he curls up again if he was unrolling.
void animate_spin(Animator& animator, float spin_left, float end_length)
{
    if (spin_left <= end_length)
    {
        animator.play(spin_end);
    }
    else if (animator.animation != "spin_start" || animator.is_finished)
    {
        animator.play("spin");
    }
}

// Landing while walking goes straight into the run, which feels more responsive.
void animate_ground(Animator& animator, bool is_walking, bool has_landed)
{
    const std::string& current = animator.animation;
    if (is_walking)
    {
        if (ends_with_hammer_down(current))
        {
            animator.play("run_start");
        }
        else if (current != "run_start" || animator.is_finished)
        {
            animator.play("run");
        }
        return;
    }
    if (has_landed)
    {
        animator.restart("land");
    }
    else if (current == "run" || current == "run_start")
    {
        animator.play("run_stop");
    }
    const bool is_settling =
        (current == "land" || current == "run_stop" || current == "hurt" ||
         current.starts_with("dash")) &&
        !animator.is_finished;
    if (!is_settling)
    {
        animator.play("idle");
    }
}

} // namespace

Entity spawn_player(World& world, Vec2 feet)
{
    const Vec2 center = feet - Vec2{0.0f, player_size.y / 2.0f};

    const Entity body = world.create();
    world.add<ember::ecs::Name>(body, {"Pablo"});
    world.add<Transform>(body, {.position = center});
    world.add<Velocity>(body);
    // Friction 0 so he slides along walls instead of sticking to them; no gravity, because
    // move_player applies its own.
    world.add<ember::ecs::RigidBody>(body, {.type = ember::ecs::BodyType::Dynamic,
                                            .friction = 0.0f,
                                            .gravity_scale = 0.0f,
                                            .is_rotation_fixed = true});
    world.add<ember::ecs::Collider>(body,
                                    {.shape = ember::ecs::ColliderShape::Box, .size = player_size});
    world.add<Interpolated>(body, {.previous = center, .current = center});

    const Entity sprite = world.create();
    world.add<ember::ecs::Name>(sprite, {"Pablo sprite"});
    world.add<Transform>(sprite, {.position = center});
    world.add<ember::ecs::Sprite>(sprite, {.layer = ember::render::layer::world});
    world.add<Animator>(sprite, {.atlas = "pablo", .animation = "idle"});
    // The pivot of Pablo's frames is between his feet
    world.add<SpriteAnchor>(sprite, {.body = body, .offset = {0.0f, player_size.y / 2.0f}});

    world.add<Player>(body, {.sprite = sprite, .health = tuning(world).max_health, .spawn = feet});
    return body;
}

void place_player(World& world, Entity entity, Vec2 feet)
{
    move_to(world, entity, feet);
    Player& player = world.get<Player>(entity);
    player = {.sprite = player.sprite,
              .is_facing_left = player.is_facing_left,
              .is_grounded = true,
              .soul = player.soul,
              .health = player.health,
              .safe_left = player.safe_left,
              .spawn = feet};
}

void bind_player_keys(ember::platform::Input& input)
{
    using ember::platform::Key;
    input.bind("left", Key::Left);
    input.bind("right", Key::Right);
    input.bind("jump", Key::Z);
    input.bind("attack", Key::X);
    input.bind("dash", Key::C);
    input.bind("gun", Key::G);
    input.bind("heal", Key::A);
    input.bind("shoot", Key::D);
}

const MovementTuning& movement_tuning(const World& world)
{
    return tuning(world);
}

void load_movement_tuning(World& world)
{
    if (world.try_resource<LoadedTuning>() == nullptr)
    {
        world.insert_resource(LoadedTuning{});
    }
    LoadedTuning& loaded = world.resource<LoadedTuning>();
    const int version = world.resource<AssetVersion>().value;
    if (loaded.version == version)
    {
        return;
    }
    loaded.version = version;
    const std::optional<std::string_view> text =
        world.resource<ember::assets::AssetCatalog>().find_text(tuning_file);
    if (!text)
    {
        ember::core::log_warning("there is no {}; Pablo moves with the default tuning",
                                 tuning_file);
        loaded.tuning = {};
        return;
    }
    std::expected<MovementTuning, ember::JsonError> read = ember::Json::parse(*text).and_then(
        [](const ember::Json& json) { return ember::from_json<MovementTuning>(json); });
    if (!read)
    {
        // A typo while tuning keeps the last good values rather than resetting everything
        ember::core::log_error("{}: {}: {}; the last good tuning stays", tuning_file,
                               read.error().path, read.error().message);
        return;
    }
    loaded.tuning = *read;
}

void load_gun_sounds(World& world)
{
    if (world.try_resource<GunSounds>() == nullptr)
    {
        world.insert_resource(GunSounds{});
    }
    GunSounds& sounds = world.resource<GunSounds>();
    const int version = world.resource<AssetVersion>().value;
    if (sounds.version == version)
    {
        return;
    }
    sounds.version = version;
    // Without a sound device there is no Audio, and the game runs silently
    auto* audio = world.try_resource<ember::platform::Audio>();
    if (audio == nullptr)
    {
        return;
    }
    const auto& catalog = world.resource<ember::assets::AssetCatalog>();
    // The copies are loaded here rather than through the asset manager, which keeps one
    // copy of a file, so they are freed here too before the new files are read
    const auto load = [&](SoundVoices& sound, std::string_view file, int count)
    {
        for (const ember::Handle<ember::Sound> voice : sound.voices)
        {
            audio->unload_sound(voice);
        }
        sound = {};
        const std::optional<std::span<const std::byte>> data = catalog.find(file);
        if (!data)
        {
            ember::core::log_error("there is no sound {}", file);
            return;
        }
        const std::string_view format = file.substr(file.rfind('.'));
        for (int i = 0; i < count; ++i)
        {
            const auto voice = audio->load_sound(*data, format);
            if (!voice)
            {
                ember::core::log_error("the sound {} cannot be loaded", file);
                return;
            }
            sound.voices.push_back(*voice);
        }
    };
    load(sounds.draw, gun_draw_sound, draw_voice_count);
    load(sounds.shoot, gun_shoot_sound, shoot_voice_count);
}

void read_player_input(World& world)
{
    const ember::platform::Input& input = world.resource<ember::platform::Input>();
    const bool is_blocked = is_typing(world);
    const MovementTuning& t = tuning(world);
    for (auto [entity, player] : world.view<Player>())
    {
        if (is_blocked)
        {
            player.move = 0.0f;
            player.is_jump_held = false;
            player.is_attack_held = false;
            player.is_heal_held = false;
            continue;
        }
        player.move = input.axis("left", "right");
        player.is_jump_held = input.is_action_down("jump");
        player.is_attack_held = input.is_action_down("attack");
        player.is_heal_held = input.is_action_down("heal");
        if (input.is_action_pressed("jump"))
        {
            player.jump_buffer = t.jump_buffer_time;
        }
        if (input.is_action_pressed("attack"))
        {
            player.attack_buffer = t.action_buffer_time;
        }
        if (input.is_action_pressed("dash"))
        {
            player.dash_buffer = t.action_buffer_time;
        }
        if (input.is_action_pressed("gun"))
        {
            player.gun_buffer = t.action_buffer_time;
        }
        if (input.is_action_pressed("shoot"))
        {
            player.shoot_buffer = t.action_buffer_time;
        }
        // He does not turn around in the middle of a dash, a swing or a hit
        const bool can_turn = player.dash_left <= 0.0f && player.attack_left <= 0.0f &&
                              player.hurt_left <= 0.0f && player.health > 0;
        if (player.move != 0.0f && can_turn)
        {
            player.is_facing_left = player.move < 0.0f;
        }
    }
}

void move_player(World& world)
{
    const MovementTuning& t = tuning(world);
    const float dt = world.resource<ember::core::Time>().fixed_delta.count();
    for (auto [entity, player, transform, velocity] :
         world.view<Player, const Transform, Velocity>())
    {
        Vec2& v = velocity.value;
        player.safe_left = std::max(0.0f, player.safe_left - dt);
        player.hurt_left = std::max(0.0f, player.hurt_left - dt);

        const bool was_grounded = player.is_grounded;
        player.is_grounded = v.y > -rising_speed && is_on_ground(world, transform.position);
        if (player.is_grounded)
        {
            player.coyote = t.coyote_time;
            player.is_jumping = false;
            player.has_landed = player.has_landed || !was_grounded;
            // A spin bounces him before he lands; if it did not, he lands as usual
            player.spin_left = 0.0f;
        }
        else
        {
            player.coyote = std::max(0.0f, player.coyote - dt);
        }
        player.can_dash = player.can_dash || player.is_grounded;

        if (player.health <= 0)
        {
            player.death_left -= dt;
            if (player.death_left <= 0.0f)
            {
                respawn(world, entity, player, t);
                continue;
            }
        }
        // Without control after a hit and when dead, but he still falls and slows down
        const bool is_helpless = player.health <= 0 || player.hurt_left > 0.0f;
        if (is_helpless)
        {
            player.jump_buffer = 0.0f;
            player.charge = 0.0f;
            player.is_charged = false;
            player.focus = 0.0f;
        }
        else
        {
            start_actions(player, t);
            use_gun(world, player, transform.position, t);
            charge_whirl(player, t, dt);
            focus(player, t, dt);
        }
        player.dash_buffer = std::max(0.0f, player.dash_buffer - dt);
        player.attack_buffer = std::max(0.0f, player.attack_buffer - dt);
        player.gun_buffer = std::max(0.0f, player.gun_buffer - dt);
        player.shoot_buffer = std::max(0.0f, player.shoot_buffer - dt);
        player.quick_shot_left = std::max(0.0f, player.quick_shot_left - dt);
        player.gun_draw_left = std::max(0.0f, player.gun_draw_left - dt);
        player.gun_away_left = std::max(0.0f, player.gun_away_left - dt);
        player.shot_wait = std::max(0.0f, player.shot_wait - dt);
        player.dash_wait = std::max(0.0f, player.dash_wait - dt);
        player.attack_left = std::max(0.0f, player.attack_left - dt);
        player.spin_left = std::max(0.0f, player.spin_left - dt);
        player.whirl_left = std::max(0.0f, player.whirl_left - dt);
        player.bounce_wait = std::max(0.0f, player.bounce_wait - dt);
        if (player.dash_left > 0.0f)
        {
            player.dash_left = std::max(0.0f, player.dash_left - dt);
            player.jump_buffer = std::max(0.0f, player.jump_buffer - dt);
            // The last step of a dash leaves him at walking speed instead of sliding on
            const float speed = player.dash_left > 0.0f ? t.dash_speed : t.run_speed;
            v = {player.is_facing_left ? -speed : speed, 0.0f};
            continue;
        }

        // Walking: speed up toward the keys' direction, slow down faster than that, so
        // turning around is snappy.
        // With the gun in his hands and while he heals he stands his ground; the keys only turn
        // him
        const bool is_standing = is_holding_gun(player) || player.focus > 0.0f;
        const float move = is_helpless || is_standing ? 0.0f : player.move;
        const bool is_pushing = move != 0.0f && v.x * move >= 0.0f;
        const float rate = player.is_grounded
                               ? (is_pushing ? t.ground_acceleration : t.ground_deceleration)
                               : (is_pushing ? t.air_acceleration : t.air_deceleration);
        // The hammer is heavy: a swing on the ground and a whirl slow him down
        float top_speed = t.run_speed;
        if (player.is_grounded && player.attack_left > 0.0f)
        {
            top_speed *= t.attack_move_factor;
        }
        else if (player.whirl_left > 0.0f)
        {
            top_speed *= t.whirl_move_factor;
        }
        // A hit throws him back at full speed until he lands
        if (player.hurt_left <= 0.0f || player.is_grounded)
        {
            v.x = approach(v.x, move * top_speed, rate * dt);
        }

        // Jumping: a press shortly before landing or shortly after leaving a ledge counts
        if (player.jump_buffer > 0.0f && player.coyote > 0.0f)
        {
            v.y = -std::sqrt(2.0f * t.rise_gravity * t.jump_height);
            player.jump_buffer = 0.0f;
            player.coyote = 0.0f;
            player.is_grounded = false;
            player.is_jumping = true;
            drop_gun(player);
        }
        player.jump_buffer = std::max(0.0f, player.jump_buffer - dt);

        if (player.is_grounded)
        {
            // Standing: the ground carries him, no gravity needed
            v.y = 0.0f;
            continue;
        }
        float gravity = v.y < 0.0f ? t.rise_gravity : t.fall_gravity;
        if (player.is_jumping && v.y < 0.0f && !player.is_jump_held)
        {
            gravity *= t.jump_cut_factor;
        }
        else if (player.is_jump_held && std::abs(v.y) < t.apex_speed)
        {
            gravity *= t.apex_factor;
        }
        v.y = std::min(v.y + gravity * dt, t.max_fall_speed);
    }
}

void hurt_player(World& world, Entity entity, Vec2 source)
{
    Player& player = world.get<Player>(entity);
    if (player.health <= 0 || player.safe_left > 0.0f)
    {
        return;
    }
    const MovementTuning& t = tuning(world);
    --player.health;
    player.has_been_hurt = true;
    play_sound(world, hurt_sound);
    player.safe_left = t.safe_time;
    player.hurt_left = t.hurt_time;
    player.death_left = t.death_time;
    player.attack_left = 0.0f;
    player.dash_left = 0.0f;
    player.spin_left = 0.0f;
    player.whirl_left = 0.0f;
    player.charge = 0.0f;
    player.is_charged = false;
    player.attack_buffer = 0.0f;
    player.dash_buffer = 0.0f;
    player.gun_buffer = 0.0f;
    player.shoot_buffer = 0.0f;
    player.focus = 0.0f;
    player.is_jumping = false;
    drop_gun(player);
    // The frames show him thrown backward, so he faces what hit him
    player.is_facing_left = source.x < world.get<Transform>(entity).position.x;
    world.get<Velocity>(entity).value = {player.is_facing_left ? t.hurt_speed : -t.hurt_speed,
                                         -t.hurt_lift};
}

void gain_soul(World& world, Entity entity)
{
    const MovementTuning& t = tuning(world);
    Player& player = world.get<Player>(entity);
    player.soul = std::min(player.soul + t.soul_per_hit, t.soul_max);
}

bool is_holding_gun(const Player& player)
{
    return player.is_gun_out || player.gun_away_left > 0.0f;
}

bool is_spinning(const Player& player)
{
    return player.spin_left > 0.0f && player.health > 0;
}

void bounce_off(World& world, Entity entity, Entity target, Vec2 point, Vec2 normal)
{
    Player& player = world.get<Player>(entity);
    Vec2& v = world.get<Velocity>(entity).value;
    // Moving away from it, he has just bounced off it or is passing by
    if (!is_spinning(player) || player.bounce_wait > 0.0f || ember::dot(v, normal) >= 0.0f)
    {
        return;
    }
    const MovementTuning& t = tuning(world);
    v.y = -std::sqrt(2.0f * t.rise_gravity * t.spin_bounce_height);
    // A wall throws him off sideways too, or spinning into it would carry him up it
    if (std::abs(normal.x) > 0.5f)
    {
        v.x = normal.x > 0.0f ? t.spin_recoil_speed : -t.spin_recoil_speed;
    }
    player.spin_left = t.spin_time;
    player.bounce_wait = bounce_pause;
    // A bounce is not a jump: releasing the key does not cut it short
    player.is_jumping = false;
    player.can_dash = true;
    world.resource<ember::core::EventBus>().publish(
        HammerStruck{.target = target, .point = point, .normal = normal});
}

void strike_with_hammer(World& world)
{
    const MovementTuning& t = tuning(world);
    const float dt = world.resource<ember::core::Time>().fixed_delta.count();
    for (auto [entity, player, transform, velocity] :
         world.view<Player, const Transform, const Velocity>())
    {
        for (const StrikeReach& reach : hammer_reaches(world, entity))
        {
            show_hitbox(world, reach.from, reach.to, reach.radius, Victim::Enemies,
                        HitboxTime::Step);
        }
        if (is_spinning(player))
        {
            // The rays reach as far as he moves in this step, so at any speed the spin hits
            // the ground before his feet do
            std::optional<ember::physics::RaycastHit> nearest;
            for (int i = 0; i < spin_ray_count; ++i)
            {
                const float angle = std::numbers::pi_v<float> * static_cast<float>(i) /
                                    static_cast<float>(spin_ray_count - 1);
                const Vec2 direction{std::cos(angle), std::sin(angle)};
                const float reach =
                    spin_radius + std::max(0.0f, ember::dot(velocity.value, direction)) * dt;
                const auto hit =
                    ember::physics::raycast(world, transform.position,
                                            transform.position + direction * reach, ~enemy_layer);
                // Only what he moves toward: not a wall he slides away from
                if (hit && ember::dot(velocity.value, hit->normal) < 0.0f &&
                    (!nearest || hit->distance < nearest->distance))
                {
                    nearest = hit;
                }
            }
            if (nearest)
            {
                bounce_off(world, entity, nearest->entity, nearest->point, nearest->normal);
            }
            continue;
        }

        const float time = 1.0f - player.attack_left / t.attack_time;
        if (player.attack_left <= 0.0f || player.has_struck || time < surface_start ||
            time > strike_end)
        {
            continue;
        }
        const Vec2 feet = transform.position + Vec2{0.0f, player_size.y / 2.0f};
        const auto place = [&player, feet](Vec2 offset)
        { return feet + Vec2{player.is_facing_left ? -offset.x : offset.x, offset.y}; };
        const HammerPose pose = hammer_at(time);
        // Along the shaft first: a wall may stand between him and the hammer head, and a ray
        // that starts inside the wall would miss it
        // Enemies are hit by `reaches` in their own module, not as surfaces
        auto hit =
            ember::physics::raycast(world, place(shoulder), place(pose.outside), ~enemy_layer);
        if (!hit)
        {
            hit =
                ember::physics::raycast(world, place(pose.center), place(pose.front), ~enemy_layer);
        }
        if (hit)
        {
            player.has_struck = true;
            world.resource<ember::core::EventBus>().publish(
                HammerStruck{.target = hit->entity, .point = hit->point, .normal = hit->normal});
            play_sound(world, strike_sound);
        }
    }
}

bool reaches(const StrikeReach& reach, const ember::Rect& rect)
{
    const Vec2 center = rect.position + rect.size * 0.5f;
    const Vec2 along = reach.to - reach.from;
    const float length = ember::dot(along, along);
    const float part =
        length > 0.0f ? std::clamp(ember::dot(center - reach.from, along) / length, 0.0f, 1.0f)
                      : 0.0f;
    const Vec2 point = reach.from + along * part;
    const Vec2 nearest{std::clamp(point.x, rect.position.x, rect.position.x + rect.size.x),
                       std::clamp(point.y, rect.position.y, rect.position.y + rect.size.y)};
    return (nearest - point).length() <= reach.radius;
}

std::vector<StrikeReach> hammer_reaches(const World& world, Entity entity)
{
    const Player& player = world.get<Player>(entity);
    const Vec2 center = world.get<Transform>(entity).position;
    if (is_spinning(player))
    {
        return {StrikeReach{.from = center, .to = center, .radius = spin_radius}};
    }
    if (player.whirl_left > 0.0f)
    {
        return {StrikeReach{.from = center - Vec2{whirl_reach, 0.0f},
                            .to = center + Vec2{whirl_reach, 0.0f},
                            .radius = whirl_radius}};
    }
    const float attack_time = tuning(world).attack_time;
    const float time = 1.0f - player.attack_left / attack_time;
    if (player.attack_left <= 0.0f || time < hammer_path.front().time || time > strike_end)
    {
        return {};
    }
    const Vec2 feet = center + Vec2{0.0f, player_size.y / 2.0f};
    const auto place = [&player, feet](Vec2 offset)
    { return feet + Vec2{player.is_facing_left ? -offset.x : offset.x, offset.y}; };
    // From where the hammer was at the last step, or where the swing starts
    const float step = world.resource<ember::core::Time>().fixed_delta.count() / attack_time;
    const float start = std::max(time - step, hammer_path.front().time);
    const int moves = std::max(1, static_cast<int>(std::ceil((time - start) / sweep_spacing)));
    std::vector<StrikeReach> reaches;
    for (int i = 0; i <= moves; ++i)
    {
        const float at = start + (time - start) * static_cast<float>(i) / static_cast<float>(moves);
        reaches.push_back(
            {.from = place(shoulder), .to = place(hammer_at(at).outside), .radius = hammer_radius});
    }
    return reaches;
}

void choose_player_animation(World& world)
{
    for (auto [entity, player, velocity] : world.view<Player, const Velocity>())
    {
        Animator* animator = world.try_get<Animator>(player.sprite);
        if (animator == nullptr)
        {
            continue;
        }
        animator->is_facing_left = player.is_facing_left;

        // Blinks while nothing can hurt him
        const bool is_dim = player.health > 0 && player.safe_left > 0.0f &&
                            std::fmod(player.safe_left * blink_rate, 1.0f) < 0.5f;
        if (auto* sprite = world.try_get<ember::ecs::Sprite>(player.sprite))
        {
            sprite->tint = {255, 255, 255, static_cast<std::uint8_t>(is_dim ? 120 : 255)};
        }

        // A dash and a swing start from where the hammer is
        const bool is_hammer_down = ends_with_hammer_down(animator->animation);
        if (player.has_been_hurt)
        {
            animator->restart(player.health > 0 ? "hurt" : "death");
        }
        else if (player.has_started_dash)
        {
            animator->restart(is_hammer_down ? "dash" : "dash_shoulder");
        }
        else if (player.has_started_attack)
        {
            animator->restart(is_hammer_down ? "attack" : "attack_shoulder");
        }
        else if (player.has_started_spin)
        {
            animator->restart("spin_start");
        }
        else if (player.has_started_whirl)
        {
            animator->restart("whirl");
        }
        else if (player.has_drawn_gun)
        {
            animator->restart("gun_draw");
        }
        else if (player.has_stowed_gun)
        {
            animator->restart("gun_away");
        }
        else if (player.has_fired)
        {
            // Every shot starts the recoil again, however fast they come
            animator->restart("gun_fire");
        }
        player.has_been_hurt = false;
        player.has_started_dash = false;
        player.has_started_attack = false;
        player.has_started_spin = false;
        player.has_started_whirl = false;
        player.has_drawn_gun = false;
        player.has_stowed_gun = false;
        player.has_fired = false;

        if (player.health <= 0 || player.hurt_left > 0.0f || player.dash_left > 0.0f ||
            player.attack_left > 0.0f || player.whirl_left > 0.0f)
        {
            // The hit, the dash, the swing or the whirl plays on, whatever else happens
        }
        else if (is_holding_gun(player))
        {
            animate_gun(*animator);
        }
        else if (player.spin_left > 0.0f)
        {
            animate_spin(*animator, player.spin_left, animation_length(world, *animator, spin_end));
        }
        else if (!player.is_grounded)
        {
            animate_air(*animator, velocity.value.y, tuning(world));
        }
        else
        {
            const bool is_walking =
                player.move != 0.0f || std::abs(velocity.value.x) > standing_speed;
            animate_ground(*animator, is_walking, player.has_landed && player.move == 0.0f);
        }
        player.has_landed = false;
    }
}

} // namespace game
