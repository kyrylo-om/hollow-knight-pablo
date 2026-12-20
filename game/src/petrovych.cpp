module game.petrovych;

import ember.assets;
import ember.common;
import ember.core;
import ember.ecs;
import ember.platform;
import ember.render;
import game.arena;
import game.assets;
import game.effects;
import game.hitboxes;
import game.level;
import game.orbs;
import game.plants;
import game.player;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Color;
using ember::Rect;
using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::Velocity;
using ember::ecs::World;
using Act = PetrovychAct;

constexpr float pi = std::numbers::pi_v<float>;
constexpr std::string_view tuning_file = "config/petrovych.json";
constexpr std::string_view atlas_name = "petrovych";
constexpr std::string_view cabbage_atlas = "cabbage";
/// He shouts and slashes the air as he throws a cabbage.
constexpr std::string_view throw_sound = "sounds/kapustochka.mp3";
constexpr std::string_view throw_slash_sound = "sounds/missing_slash.mp3";
/// When the club strikes, and when it hits Pablo.
constexpr std::string_view club_sound = "sounds/bat_hit_ball.mp3";
constexpr std::string_view club_hit_sound = "sounds/bloody_metal.mp3";
/// Ticking clocks when the gates shut behind Pablo.
constexpr std::string_view gates_sound = "sounds/rabbit_clocks.mp3";
/// When he flies into a rage.
constexpr std::string_view rage_sound = "sounds/patryk.mp3";
/// When the hammer hurts him, and when it gives him the last blow.
constexpr std::string_view hammer_sound = "sounds/hammer_impact.mp3";
constexpr std::string_view hammer_defeat_sound = "sounds/frying_pan.mp3";
/// When he is dead and the gates open.
constexpr std::string_view victory_sound = "sounds/victory.mp3";

// He is behind Pablo, so that the hero is always in sight
constexpr int boss_layer = ember::render::layer::world - 1;
// Falling cabbages come out from behind the ceiling
constexpr int rain_layer = ember::render::layer::world - 11;

/// His body, which hurts Pablo and takes blows: without the ears and the club.
constexpr Vec2 calm_size{95.0f, 225.0f};
constexpr Vec2 rage_size{140.0f, 232.0f};
/// How far from the sides of the arena he stays.
constexpr float side_margin = 120.0f;

/// Where a blow hurts, relative to his feet when he faces right: from `left` to `right` and
/// `height` up from the ground.
struct Zone
{
    float left = 0.0f;
    float right = 0.0f;
    float height = 0.0f;
};
// Measured from the frames that show the blows
constexpr Zone club_zone{12.0f, 156.0f, 150.0f};
constexpr Zone slam_zone{19.0f, 231.0f, 138.0f};
constexpr Zone swing_zone{-166.0f, 216.0f, 201.0f};
constexpr Zone claw_zone{12.0f, 219.0f, 162.0f};
/// How long a blow hurts after it has landed.
constexpr float blow_time = 0.16f;

constexpr float hop_height = 85.0f;
constexpr float hop_time = 0.42f;
constexpr float leap_height = 190.0f;
/// How fast he drops to the ground when a jump is cut short.
constexpr float fall_speed = 900.0f;
/// He aims the club rather than himself at Pablo.
constexpr float club_reach = 94.0f;
/// The step between the two blows of a double slam.
constexpr float slam_step = 130.0f;
constexpr float claw_step = 150.0f;
/// Distances from Pablo at which he counts as close, and as far away.
constexpr float close_distance = 240.0f;
constexpr float far_distance = 560.0f;

/// The claws are raised this long before they strike, and strike this long.
constexpr float claw_windup = 0.36f;
constexpr float claw_strike = 0.2f;
constexpr float claw_time = 0.8f;
constexpr float roar_time = 1.7f;
constexpr float stagger_time = 1.0f;
/// He recoils before his first roar.
constexpr float rage_pause = 0.5f;
constexpr float flash_time = 0.1f;
/// Pause before the first attack of the fight, and from his death until the gates open.
constexpr float first_rest = 1.1f;
constexpr float open_delay = 0.8f;

constexpr float cabbage_radius = 34.0f;
constexpr float cabbage_gravity = 1500.0f;
constexpr float cabbage_bounce = 640.0f;
constexpr float rain_gravity = 1100.0f;
/// Leaves trickle from the ceiling this long before a cabbage falls there.
constexpr float rain_warning = 0.55f;
/// Where a cabbage leaves his hand, relative to his feet when he faces right.
constexpr Vec2 throwing_hand{170.0f, -112.0f};

constexpr Vec2 wave_size{52.0f, 62.0f};
constexpr float wave_stones = 58.0f;

constexpr Color white{255, 255, 255, 255};
constexpr Color hit_tint{255, 185, 170, 255};

/// The tuning in use and the asset version it was read from.
struct LoadedTuning
{
    PetrovychTuning tuning{};
    int version = -1;
};

/// What lasts longer than one fight.
struct PetrovychStory
{
    bool is_defeated = false;
    std::minstd_rand random{17};
};

const PetrovychTuning& tuning(const World& world)
{
    return world.resource<LoadedTuning>().tuning;
}

float random_between(World& world, float low, float high)
{
    return std::uniform_real_distribution<float>{low,
                                                 high}(world.resource<PetrovychStory>().random);
}

float side_of(const Petrovych& boss)
{
    return boss.is_facing_left ? -1.0f : 1.0f;
}

Vec2 body_size(const Petrovych& boss)
{
    return boss.is_raging ? rage_size : calm_size;
}

ember::ecs::Collider body_collider(const Petrovych& boss)
{
    const Vec2 size = body_size(boss);
    // Nothing is pushed: Pablo runs through him and is hurt, and he moves by himself. The mask
    // only lets the rays of shots find him (see enemy_layer).
    return {.shape = ember::ecs::ColliderShape::Box,
            .size = size,
            .offset = {0.0f, -size.y / 2.0f},
            .layer = enemy_layer,
            .mask = enemy_layer};
}

bool overlaps(const Rect& a, const Rect& b)
{
    return a.position.x < b.position.x + b.size.x && b.position.x < a.position.x + a.size.x &&
           a.position.y < b.position.y + b.size.y && b.position.y < a.position.y + a.size.y;
}

Rect standing_at(Vec2 feet, Vec2 size)
{
    return {.position = {feet.x - size.x / 2.0f, feet.y - size.y}, .size = size};
}

Rect around(Vec2 center, Vec2 size)
{
    return {.position = center - size * 0.5f, .size = size};
}

// Hurts Pablo if he touches the rectangle; true if it took his health.
bool hurt_in(World& world, Entity player, const Rect& rect, Vec2 source)
{
    show_hitbox(world, rect, Victim::Pablo, HitboxTime::Step);
    if (!overlaps(around(world.get<Transform>(player).position, player_size), rect))
    {
        return false;
    }
    const int health = world.get<Player>(player).health;
    hurt_player(world, player, source);
    return world.get<Player>(player).health < health;
}

// Seconds from the start of the animation to its frame, counted from 1; past the last frame,
// the length of the animation.
float frame_start(const World& world, std::string_view name, std::size_t frame)
{
    const SpriteAtlas* atlas = world.resource<SpriteAtlases>().find(atlas_name);
    const AtlasAnimation* animation = atlas != nullptr ? atlas->find_animation(name) : nullptr;
    if (animation == nullptr)
    {
        return 0.0f;
    }
    return std::ranges::fold_left(animation->durations | std::views::take(frame - 1), 0.0f,
                                  std::plus{});
}

float length_of(const World& world, std::string_view name)
{
    return frame_start(world, name, std::numeric_limits<std::size_t>::max());
}

// Shows the animation at a moment of it, so that the picture always fits what he does.
void pose(World& world, const Petrovych& boss, std::string_view name, float time)
{
    Animator& animator = world.get<Animator>(boss.sprite);
    animator.play(name);
    animator.speed = 0.0f;
    animator.time = std::max(time, 0.0f);
}

void loop(World& world, const Petrovych& boss, std::string_view name)
{
    Animator& animator = world.get<Animator>(boss.sprite);
    animator.play(name);
    animator.speed = 1.0f;
}

void stand(World& world, const Petrovych& boss)
{
    loop(world, boss, boss.is_raging ? "rage_idle" : "idle");
}

// Earth and moss thrown up from the ground.
void throw_dust(World& world, const Petrovych& boss, Vec2 point, std::uint32_t count)
{
    world.get<Transform>(boss.dust).position = point;
    world.get<ember::ecs::Emitter>(boss.dust).burst_count += count;
}

void show_effect(World& world, std::string_view atlas, std::string_view animation, Vec2 point)
{
    const Entity effect = world.create();
    world.add<ember::ecs::Name>(effect, {std::format("{} {}", atlas, animation)});
    world.add<Transform>(effect, {.position = point});
    world.add<ember::ecs::Sprite>(effect, {.layer = boss_layer});
    world.add<Animator>(effect, {.atlas = std::string{atlas}, .animation = std::string{animation}});
    world.add<Effect>(effect, {.point = point});
}

void create_cabbage(World& world, Level& level, Vec2 position, const Cabbage& settings,
                    bool is_thorny)
{
    const Entity body = world.create();
    world.add<ember::ecs::Name>(body, {"cabbage"});
    world.add<Transform>(body, {.position = position});
    world.add<Velocity>(body);
    world.add<ember::ecs::RigidBody>(body, {.type = ember::ecs::BodyType::Kinematic});
    world.add<ember::ecs::Collider>(body, {.shape = ember::ecs::ColliderShape::Circle,
                                           .radius = cabbage_radius,
                                           .layer = enemy_layer,
                                           .mask = enemy_layer});
    world.add<Interpolated>(body, {.previous = position, .current = position});

    const Entity sprite = world.create();
    world.add<ember::ecs::Name>(sprite, {"cabbage sprite"});
    world.add<Transform>(sprite, {.position = position});
    world.add<ember::ecs::Sprite>(sprite, {.layer = is_thorny ? boss_layer : rain_layer});
    world.add<Animator>(
        sprite, {.atlas = std::string{cabbage_atlas}, .animation = is_thorny ? "thorny" : "spin"});
    world.add<SpriteAnchor>(sprite, {.body = body});

    Cabbage cabbage = settings;
    cabbage.sprite = sprite;
    world.add<Cabbage>(body, cabbage);
    level.entities.append_range(std::array{body, sprite});
}

void remove_cabbage(World& world, Entity entity)
{
    const Entity sprite = world.get<Cabbage>(entity).sprite;
    world.destroy(sprite);
    world.destroy(entity);
}

void burst_cabbage(World& world, Entity entity)
{
    show_effect(world, cabbage_atlas, "burst", world.get<Transform>(entity).position);
    remove_cabbage(world, entity);
}

// Everything he has thrown goes when he dies or the fight starts over.
void clear_hazards(World& world, bool is_bursting)
{
    std::vector<Entity> cabbages;
    for (auto [entity, cabbage] : world.view<const Cabbage>())
    {
        cabbages.push_back(entity);
    }
    for (const Entity entity : cabbages)
    {
        is_bursting ? burst_cabbage(world, entity) : remove_cabbage(world, entity);
    }
    std::vector<Entity> waves;
    for (auto [entity, wave] : world.view<const GroundWave>())
    {
        waves.push_back(entity);
    }
    for (const Entity entity : waves)
    {
        world.destroy(entity);
    }
}

float floor_of(const ArenaPlan& plan)
{
    return plan.area.y + plan.area.height;
}

float inside(const ArenaPlan& plan, float x)
{
    return std::clamp(x, plan.area.x + side_margin, plan.area.x + plan.area.width - side_margin);
}

void create_petrovych(World& world, Level& level)
{
    const ArenaPlan& plan = level.data.arena;
    const Vec2 feet{plan.boss_x, floor_of(plan)};

    const Entity dust = world.create();
    world.add<ember::ecs::Name>(dust, {"Petrovych dust"});
    world.add<Transform>(dust, {.position = feet});
    world.add<ember::ecs::Emitter>(dust, {.is_emitting = false,
                                          .lifetime = std::chrono::duration<float>{0.55f},
                                          .min_speed = 80.0f,
                                          .max_speed = 430.0f,
                                          .direction = -pi / 2.0f,
                                          .spread = 1.25f,
                                          .acceleration = {0.0f, 900.0f},
                                          .start_color = {150, 160, 110, 235},
                                          .end_color = {60, 60, 45, 0},
                                          .start_size = 8.0f,
                                          .end_size = 2.0f});

    const Entity sprite = world.create();
    world.add<ember::ecs::Name>(sprite, {"Petrovych sprite"});
    world.add<Transform>(sprite, {.position = feet});
    world.add<ember::ecs::Sprite>(sprite, {.layer = boss_layer});
    world.add<Animator>(
        sprite, {.atlas = std::string{atlas_name}, .animation = "idle", .is_facing_left = true});

    const Petrovych boss{.sprite = sprite, .dust = dust, .health = tuning(world).health};
    const Entity body = world.create();
    world.add<ember::ecs::Name>(body, {"Petrovych"});
    world.add<Transform>(body, {.position = feet});
    world.add<Velocity>(body);
    world.add<ember::ecs::RigidBody>(body, {.type = ember::ecs::BodyType::Kinematic});
    world.add<ember::ecs::Collider>(body, body_collider(boss));
    world.add<Interpolated>(body, {.previous = feet, .current = feet});
    world.add<SpriteAnchor>(sprite, {.body = body});
    world.add<Petrovych>(body, boss);
    level.entities.append_range(std::array{dust, sprite, body});
}

Entity find_petrovych(World& world)
{
    for (auto [entity, boss] : world.view<const Petrovych>())
    {
        return entity;
    }
    return {};
}

/// What he needs to know to act in a step.
struct Scene
{
    World& world;
    Level& level;
    const ArenaPlan& plan;
    /// Where his feet are; changing it moves him.
    Vec2& feet;
    /// The center of Pablo.
    Vec2 target{};
    float dt = 0.0f;
};

void start(Petrovych& boss, Act act)
{
    if (act != Act::Resting)
    {
        boss.last = act;
    }
    boss.act = act;
    boss.time = 0.0f;
    boss.done = 0;
}

void rest(Scene& scene, Petrovych& boss)
{
    const PetrovychTuning& t = tuning(scene.world);
    start(boss, Act::Resting);
    boss.length =
        (boss.is_raging ? t.rage_rest_time : t.rest_time) * random_between(scene.world, 0.7f, 1.3f);
}

void face_target(const Scene& scene, Petrovych& boss)
{
    boss.is_facing_left = scene.target.x < scene.feet.x;
}

void start_jump(Scene& scene, Petrovych& boss, float to_x, float flight)
{
    boss.from_x = scene.feet.x;
    boss.to_x = inside(scene.plan, to_x);
    boss.flight = flight;
}

// Puts him on the arc of his jump. Returns whether he has landed.
bool fly(Scene& scene, const Petrovych& boss, float time, float height)
{
    const float part = std::clamp(time / boss.flight, 0.0f, 1.0f);
    scene.feet = {boss.from_x + (boss.to_x - boss.from_x) * part,
                  floor_of(scene.plan) - 4.0f * height * part * (1.0f - part)};
    return part >= 1.0f;
}

// Brings him down to the ground if what he does now started in the middle of a jump: he can
// fly into a rage, stagger or die in the air.
void fall(Scene& scene)
{
    scene.feet.y = std::min(floor_of(scene.plan), scene.feet.y + fall_speed * scene.dt);
}

void step_forward(Scene& scene, const Petrovych& boss, float distance)
{
    scene.feet.x = inside(scene.plan, scene.feet.x + side_of(boss) * distance);
}

void start_hop(Scene& scene, Petrovych& boss)
{
    const float distance = std::abs(scene.target.x - scene.feet.x);
    const float longest = tuning(scene.world).hop_distance;
    // Closer if Pablo is far away, back if he is close
    const float way = distance < close_distance ? -longest : std::min(longest, distance - 120.0f);
    start(boss, Act::Hopping);
    start_jump(scene, boss, scene.feet.x + side_of(boss) * way, hop_time);
}

void choose_act(Scene& scene, Petrovych& boss)
{
    face_target(scene, boss);
    const float distance = std::abs(scene.target.x - scene.feet.x);
    const bool is_close = distance < close_distance;
    const bool is_far = distance > far_distance;

    /// An act and how likely it is.
    struct Choice
    {
        Act act;
        float weight = 0.0f;
    };
    std::vector<Choice> choices;
    if (!boss.is_raging)
    {
        choices = {{Act::Leaping, 3.0f}, {Act::Hopping, is_close ? 1.5f : 1.0f}};
    }
    else
    {
        choices = {{Act::Clawing, is_close ? 3.0f : 0.0f},
                   {Act::DoubleSlamming, is_close ? 2.0f : (is_far ? 0.0f : 1.5f)},
                   {Act::Swinging, is_far ? 0.5f : 2.0f},
                   {Act::Slamming, is_close ? 0.5f : 2.0f},
                   {Act::Throwing, is_close ? 0.0f : 2.0f},
                   {Act::Roaring, boss.rain_left <= 0.0f ? 2.5f : 0.0f},
                   {Act::Hopping, is_close ? 0.7f : 1.0f}};
    }
    for (Choice& choice : choices)
    {
        // In the calm phase he has little else to do than to leap
        if (choice.act == boss.last)
        {
            choice.weight *= boss.is_raging ? 0.15f : 0.6f;
        }
    }
    const float sum =
        std::ranges::fold_left(choices | std::views::transform(&Choice::weight), 0.0f, std::plus{});
    float pick = random_between(scene.world, 0.0f, sum);
    Act act = choices.front().act;
    for (const Choice& choice : choices)
    {
        if (choice.weight > 0.0f)
        {
            act = choice.act;
            pick -= choice.weight;
            if (pick <= 0.0f)
            {
                break;
            }
        }
    }
    if (act == Act::Hopping)
    {
        start_hop(scene, boss);
        return;
    }
    start(boss, act);
}

Rect place(const Scene& scene, const Petrovych& boss, const Zone& zone)
{
    const float left = boss.is_facing_left ? -zone.right : zone.left;
    return {.position = scene.feet + Vec2{left, -zone.height},
            .size = {zone.right - zone.left, zone.height}};
}

bool hurt_in_zone(Scene& scene, const Petrovych& boss, const Zone& zone)
{
    return hurt_in(scene.world, scene.level.player, place(scene, boss, zone),
                   scene.feet - Vec2{0.0f, body_size(boss).y / 2.0f});
}

void club_in_zone(Scene& scene, const Petrovych& boss, const Zone& zone)
{
    if (hurt_in_zone(scene, boss, zone))
    {
        play_sound(scene.world, club_hit_sound);
    }
}

// The moment a club hits the ground: the ground shakes and the plants there break.
void hit_ground(Scene& scene, const Petrovych& boss, const Zone& zone, float shake)
{
    const Rect rect = place(scene, boss, zone);
    const float y = floor_of(scene.plan);
    throw_dust(scene.world, boss, {rect.position.x + rect.size.x * 0.5f + side_of(boss) * 25.0f, y},
               45);
    shake_camera(scene.world, shake);
    play_sound(scene.world, club_sound);
    strike_plants(scene.world,
                  {.from = {rect.position.x, y - 30.0f},
                   .to = {rect.position.x + rect.size.x, y - 30.0f},
                   .radius = 40.0f},
                  scene.feet.x);
}

void send_wave(Scene& scene, const Petrovych& boss)
{
    World& world = scene.world;
    const Entity wave = world.create();
    const Vec2 point{scene.feet.x + side_of(boss) * slam_zone.right, floor_of(scene.plan)};
    world.add<ember::ecs::Name>(wave, {"ground wave"});
    world.add<Transform>(wave, {.position = point});
    world.add<ember::ecs::Emitter>(wave, {.emission_rate = 260.0f,
                                          .lifetime = std::chrono::duration<float>{0.35f},
                                          .min_speed = 60.0f,
                                          .max_speed = 330.0f,
                                          .direction = -pi / 2.0f,
                                          .spread = 0.5f,
                                          .acceleration = {0.0f, 700.0f},
                                          .start_color = {190, 190, 130, 240},
                                          .end_color = {120, 50, 35, 0},
                                          .start_size = 8.0f,
                                          .end_size = 2.0f});
    world.add<GroundWave>(wave, {.direction = side_of(boss), .since_stones = wave_stones});
    scene.level.entities.push_back(wave);
}

void throw_cabbage(Scene& scene, const Petrovych& boss)
{
    const Vec2 hand = scene.feet + Vec2{side_of(boss) * throwing_hand.x, throwing_hand.y};
    const Vec2 way = scene.target - hand;
    // Always forward, even if Pablo is behind him by now
    const float distance = std::max(side_of(boss) * way.x, 60.0f);
    const float flight = std::clamp(distance / 850.0f, 0.5f, 0.95f);
    const Vec2 velocity{side_of(boss) * distance / flight,
                        way.y / flight - 0.5f * cabbage_gravity * flight};
    create_cabbage(scene.world, scene.level, hand, {.velocity = velocity, .bounces = 2}, true);
    play_sound(scene.world, throw_sound);
    play_sound(scene.world, throw_slash_sound);
}

// One of the cabbages of a roar: every other one above Pablo, the others anywhere.
void drop_cabbage(Scene& scene, const Petrovych& boss, int number)
{
    const Block& area = scene.plan.area;
    const float x = number % 2 == 0
                        ? scene.target.x + random_between(scene.world, -70.0f, 70.0f)
                        : area.x + area.width * random_between(scene.world, 0.08f, 0.92f);
    const Vec2 point{inside(scene.plan, x), area.y - cabbage_radius};
    create_cabbage(scene.world, scene.level, point, {.wait = rain_warning}, false);
    throw_dust(scene.world, boss, {point.x, area.y + 6.0f}, 14);
}

void act_leap(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const float take_off = frame_start(world, "attack", 5);
    const float impact = frame_start(world, "attack", 6);
    if (boss.time < take_off)
    {
        face_target(scene, boss);
        pose(world, boss, "attack", boss.time);
        return;
    }
    if (boss.done == 0)
    {
        boss.done = 1;
        const float longest = tuning(world).leap_distance;
        const float way = std::clamp(scene.target.x - side_of(boss) * club_reach - scene.feet.x,
                                     -longest, longest);
        start_jump(scene, boss, scene.feet.x + way, 0.42f + 0.3f * std::abs(way) / longest);
        throw_dust(world, boss, scene.feet, 14);
    }
    const float in_air = boss.time - take_off;
    if (in_air < boss.flight)
    {
        fly(scene, boss, in_air, leap_height);
        pose(world, boss, "attack", take_off);
        return;
    }
    fly(scene, boss, boss.flight, leap_height);
    const float landed = in_air - boss.flight;
    if (boss.done == 1)
    {
        boss.done = 2;
        hit_ground(scene, boss, club_zone, 6.0f);
    }
    if (landed < blow_time)
    {
        club_in_zone(scene, boss, club_zone);
    }
    pose(world, boss, "attack", impact + landed);
    if (impact + landed >= length_of(world, "attack"))
    {
        rest(scene, boss);
    }
}

void act_slam(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const float impact = frame_start(world, "rage_slam", 5);
    pose(world, boss, "rage_slam", boss.time);
    if (boss.time < impact)
    {
        return;
    }
    if (boss.done == 0)
    {
        boss.done = 1;
        hit_ground(scene, boss, slam_zone, 9.0f);
        send_wave(scene, boss);
    }
    if (boss.time < impact + blow_time)
    {
        club_in_zone(scene, boss, slam_zone);
    }
    if (boss.time >= length_of(world, "rage_slam"))
    {
        rest(scene, boss);
    }
}

void act_double_slam(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const std::array impacts{frame_start(world, "rage_double", 3),
                             frame_start(world, "rage_double", 6)};
    const float raised = frame_start(world, "rage_double", 4);
    pose(world, boss, "rage_double", boss.time);
    if (boss.time >= raised && boss.time < impacts[1])
    {
        if (boss.time - scene.dt < raised)
        {
            face_target(scene, boss);
        }
        step_forward(scene, boss, slam_step * scene.dt / (impacts[1] - raised));
    }
    for (std::size_t i = 0; i < impacts.size(); ++i)
    {
        if (boss.time < impacts[i])
        {
            break;
        }
        if (boss.done == static_cast<int>(i))
        {
            ++boss.done;
            hit_ground(scene, boss, slam_zone, 7.0f);
        }
        if (boss.time < impacts[i] + blow_time)
        {
            club_in_zone(scene, boss, slam_zone);
        }
    }
    if (boss.time >= length_of(world, "rage_double"))
    {
        rest(scene, boss);
    }
}

void act_swing(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const float begin = frame_start(world, "rage_swing", 4);
    const float end = frame_start(world, "rage_swing", 7);
    // The windup is stretched, so that Pablo has time to jump
    constexpr float windup = 0.5f;
    constexpr float rush = 0.42f;
    if (boss.time < windup)
    {
        pose(world, boss, "rage_swing", boss.time / windup * begin);
        return;
    }
    const float part = (boss.time - windup) / rush;
    if (part < 1.0f)
    {
        if (boss.done == 0)
        {
            boss.done = 1;
            play_sound(world, club_sound);
        }
        pose(world, boss, "rage_swing", begin + part * (end - begin));
        step_forward(scene, boss, tuning(world).swing_distance * scene.dt / rush);
        club_in_zone(scene, boss, swing_zone);
        strike_plants(world,
                      {.from = scene.feet - Vec2{88.0f, 62.0f},
                       .to = scene.feet + Vec2{88.0f, -62.0f},
                       .radius = 75.0f},
                      scene.feet.x);
        throw_dust(world, boss, scene.feet, 2);
        return;
    }
    const float after = end + boss.time - windup - rush;
    pose(world, boss, "rage_swing", after);
    if (after >= length_of(world, "rage_swing") + 0.15f)
    {
        rest(scene, boss);
    }
}

void act_throw(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const float release = frame_start(world, "rage_throw", 6);
    if (boss.time < frame_start(world, "rage_throw", 4))
    {
        face_target(scene, boss);
    }
    pose(world, boss, "rage_throw", boss.time);
    if (boss.done == 0 && boss.time >= release)
    {
        boss.done = 1;
        throw_cabbage(scene, boss);
    }
    if (boss.time >= length_of(world, "rage_throw"))
    {
        rest(scene, boss);
    }
}

void act_claw(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    const float lunge = 0.0f;
    const float raised = frame_start(world, "claw", 2);
    if (boss.time < claw_windup)
    {
        pose(world, boss, "claw", raised);
        return;
    }
    if (boss.time < claw_windup + claw_strike)
    {
        step_forward(scene, boss, claw_step * scene.dt / claw_strike);
        hurt_in_zone(scene, boss, claw_zone);
    }
    pose(world, boss, "claw", lunge);
    if (boss.time >= claw_time)
    {
        rest(scene, boss);
    }
}

void act_roar(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    fall(scene);
    // The rage starts with a recoil, which also turns him into his other self
    const bool is_first = boss.last == Act::Staggering;
    const float start_time = is_first ? rage_pause : 0.0f;
    if (boss.time < start_time)
    {
        pose(world, boss, "hurt", boss.time);
        return;
    }
    loop(world, boss, "roar");
    shake_camera(world, 3.5f);
    const PetrovychTuning& t = tuning(world);
    const float time = boss.time - start_time;
    const float pause = (roar_time - 0.3f) / static_cast<float>(std::max(t.cabbage_count, 1));
    while (boss.done < t.cabbage_count && time >= 0.2f + pause * static_cast<float>(boss.done))
    {
        drop_cabbage(scene, boss, boss.done);
        ++boss.done;
    }
    if (time >= roar_time)
    {
        boss.last = Act::Roaring;
        boss.rain_left = t.rain_wait;
        rest(scene, boss);
    }
}

void act_dying(Scene& scene, Petrovych& boss)
{
    World& world = scene.world;
    fall(scene);
    pose(world, boss, "death", boss.time);
    const float length = length_of(world, "death");
    if (boss.done == 0 && boss.time >= frame_start(world, "death", 4))
    {
        boss.done = 1;
        throw_dust(world, boss, scene.feet, 60);
        shake_camera(world, 5.0f);
    }
    if (boss.time >= length + open_delay)
    {
        boss.act = Act::Dead;
        clear_arena(world);
        play_sound(world, victory_sound);
    }
}

void act(Scene& scene, Petrovych& boss)
{
    boss.time += scene.dt;
    switch (boss.act)
    {
        case Act::Waiting:
            stand(scene.world, boss);
            return;
        case Act::Resting:
            stand(scene.world, boss);
            face_target(scene, boss);
            // He does not go on hitting Pablo when he is down
            if (boss.time >= boss.length && scene.world.get<Player>(scene.level.player).health > 0)
            {
                choose_act(scene, boss);
            }
            return;
        case Act::Hopping:
            stand(scene.world, boss);
            if (fly(scene, boss, boss.time, hop_height))
            {
                throw_dust(scene.world, boss, scene.feet, 12);
                shake_camera(scene.world, boss.is_raging ? 3.0f : 0.0f);
                rest(scene, boss);
                boss.length *= 0.4f;
            }
            return;
        case Act::Leaping:
            act_leap(scene, boss);
            return;
        case Act::Slamming:
            act_slam(scene, boss);
            return;
        case Act::DoubleSlamming:
            act_double_slam(scene, boss);
            return;
        case Act::Swinging:
            act_swing(scene, boss);
            return;
        case Act::Throwing:
            act_throw(scene, boss);
            return;
        case Act::Clawing:
            act_claw(scene, boss);
            return;
        case Act::Roaring:
            act_roar(scene, boss);
            return;
        case Act::Staggering:
            fall(scene);
            pose(scene.world, boss, "hurt", boss.time);
            if (boss.time >= stagger_time)
            {
                rest(scene, boss);
            }
            return;
        case Act::Dying:
            act_dying(scene, boss);
            return;
        case Act::Dead:
            return;
    }
}

// While he turns into his other self he cannot be hurt.
bool can_be_hurt(const Petrovych& boss)
{
    const bool is_turning = boss.act == Act::Roaring && boss.last == Act::Staggering;
    return boss.health > 0 && boss.act != Act::Waiting && !is_turning;
}

// Returns whether the blow hurt him
bool take_damage(World& world, Entity entity, int damage)
{
    Petrovych& boss = world.get<Petrovych>(entity);
    if (!can_be_hurt(boss))
    {
        return false;
    }
    const PetrovychTuning& t = tuning(world);
    boss.health = std::max(0, boss.health - damage);
    boss.damage += damage;
    boss.flash_left = flash_time;
    if (boss.health == 0)
    {
        start(boss, Act::Dying);
        world.resource<PetrovychStory>().is_defeated = true;
        clear_hazards(world, true);
        shake_camera(world, 10.0f);
    }
    else if (!boss.is_raging &&
             static_cast<float>(boss.health) <= static_cast<float>(t.health) * t.rage_part)
    {
        start(boss, Act::Roaring);
        boss.last = Act::Staggering;
        boss.is_raging = true;
        boss.damage = 0;
        world.get<ember::ecs::Collider>(entity) = body_collider(boss);
        shake_camera(world, 8.0f);
        play_sound(world, rage_sound);
    }
    else if (boss.is_raging && boss.damage >= t.stagger_damage && boss.act != Act::Staggering)
    {
        boss.damage = 0;
        start(boss, Act::Staggering);
    }
    return true;
}

// The hammer hits him once per swing, whirl and turn of a spin, which gives Pablo soul, and
// bursts cabbages.
void take_blows(World& world, Entity entity, const Player& player)
{
    const std::vector<StrikeReach> hammer = hammer_reaches(world, world.resource<Level>().player);
    const auto is_reached = [&hammer](const Rect& rect)
    {
        return std::ranges::any_of(hammer, [&rect](const StrikeReach& reach)
                                   { return reaches(reach, rect); });
    };
    Petrovych& boss = world.get<Petrovych>(entity);
    const float left = std::max({player.attack_left, player.spin_left, player.whirl_left});
    // A new blow has more time left than the last one had
    if (left > boss.blow_left)
    {
        boss.is_struck = false;
    }
    boss.blow_left = left;
    if (hammer.empty())
    {
        return;
    }
    const Rect body = standing_at(world.get<Transform>(entity).position, body_size(boss));
    if (!boss.is_struck && is_reached(body))
    {
        boss.is_struck = true;
        const PetrovychTuning& t = tuning(world);
        const int damage = is_spinning(player)        ? t.spin_damage
                           : player.whirl_left > 0.0f ? t.whirl_damage
                                                      : t.swing_damage;
        if (take_damage(world, entity, damage))
        {
            gain_soul(world, world.resource<Level>().player);
            const bool is_defeated = world.get<Petrovych>(entity).health == 0;
            play_sound(world, is_defeated ? hammer_defeat_sound : hammer_sound);
        }
    }
    std::vector<Entity> hit;
    for (auto [cabbage_entity, cabbage, transform] : world.view<const Cabbage, const Transform>())
    {
        if (is_reached(around(transform.position, {cabbage_radius, cabbage_radius})))
        {
            hit.push_back(cabbage_entity);
        }
    }
    for (const Entity cabbage : hit)
    {
        burst_cabbage(world, cabbage);
    }
}

void move_cabbages(World& world, const Level& level, float dt)
{
    const ArenaPlan& plan = level.data.arena;
    std::vector<Entity> done;
    for (auto [entity, cabbage, transform, velocity] :
         world.view<Cabbage, const Transform, Velocity>())
    {
        if (cabbage.wait > 0.0f)
        {
            cabbage.wait -= dt;
            continue;
        }
        const bool is_thrown = world.get<Animator>(cabbage.sprite).animation == "thorny";
        cabbage.velocity.y += (is_thrown ? cabbage_gravity : rain_gravity) * dt;
        const Vec2 next = transform.position + cabbage.velocity * dt;
        const bool is_at_wall = next.x < plan.area.x + cabbage_radius ||
                                next.x > plan.area.x + plan.area.width - cabbage_radius;
        if (next.y > floor_of(plan) - cabbage_radius && cabbage.velocity.y > 0.0f)
        {
            if (cabbage.bounces == 0)
            {
                done.push_back(entity);
                continue;
            }
            --cabbage.bounces;
            cabbage.velocity.y = -cabbage_bounce;
            cabbage.velocity.x *= 0.85f;
        }
        else if (is_at_wall)
        {
            done.push_back(entity);
            continue;
        }
        velocity.value = cabbage.velocity;
    }
    for (const Entity entity : done)
    {
        burst_cabbage(world, entity);
        shake_camera(world, 2.0f);
    }
}

void touch_cabbages(World& world, Entity player)
{
    // A little smaller than it looks, because its leaves and thorns are thin
    constexpr float touching = cabbage_radius * 1.5f;
    const Rect body = around(world.get<Transform>(player).position, player_size);
    std::vector<Entity> hit;
    for (auto [entity, cabbage, transform] : world.view<const Cabbage, const Transform>())
    {
        if (cabbage.wait > 0.0f)
        {
            continue;
        }
        const Rect rect = around(transform.position, {touching, touching});
        show_hitbox(world, rect, Victim::Pablo, HitboxTime::Step);
        if (overlaps(body, rect))
        {
            hit.push_back(entity);
        }
    }
    for (const Entity entity : hit)
    {
        hurt_player(world, player, world.get<Transform>(entity).position);
        burst_cabbage(world, entity);
    }
}

void move_waves(World& world, const Level& level, float dt)
{
    const Block& area = level.data.arena.area;
    const float speed = tuning(world).wave_speed;
    std::vector<Entity> gone;
    std::vector<Vec2> stones;
    for (auto [entity, wave, transform] : world.view<GroundWave, Transform>())
    {
        transform.position.x += wave.direction * speed * dt;
        wave.since_stones += speed * dt;
        if (transform.position.x < area.x || transform.position.x > area.x + area.width)
        {
            gone.push_back(entity);
            continue;
        }
        if (wave.since_stones >= wave_stones)
        {
            wave.since_stones = 0.0f;
            stones.push_back(transform.position);
        }
        hurt_in(world, level.player, standing_at(transform.position, wave_size),
                transform.position - Vec2{wave.direction * 40.0f, 0.0f});
    }
    for (const Vec2 point : stones)
    {
        show_effect(world, "impact", "strike", point);
        strike_plants(world, {.from = point, .to = point, .radius = 45.0f}, point.x);
    }
    for (const Entity entity : gone)
    {
        world.destroy(entity);
    }
}

} // namespace

const PetrovychTuning& petrovych_tuning(const World& world)
{
    return tuning(world);
}

void load_petrovych_tuning(World& world)
{
    if (world.try_resource<LoadedTuning>() == nullptr)
    {
        world.insert_resource(LoadedTuning{});
        world.insert_resource(PetrovychStory{});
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
        ember::core::log_warning("there is no {}; Petrovych fights with the default tuning",
                                 tuning_file);
        loaded.tuning = {};
        return;
    }
    std::expected<PetrovychTuning, ember::JsonError> read = ember::Json::parse(*text).and_then(
        [](const ember::Json& json) { return ember::from_json<PetrovychTuning>(json); });
    if (!read)
    {
        ember::core::log_error("{}: {}: {}; the last good tuning stays", tuning_file,
                               read.error().path, read.error().message);
        return;
    }
    loaded.tuning = *read;
}

void run_petrovych(World& world)
{
    Level* level = world.try_resource<Level>();
    ArenaState* arena = world.try_resource<ArenaState>();
    if (level == nullptr || arena == nullptr || !world.is_alive(level->player) ||
        level->data.arena.boss_x <= 0.0f)
    {
        return;
    }
    Entity entity = find_petrovych(world);
    if (!world.is_alive(entity))
    {
        if (world.resource<PetrovychStory>().is_defeated)
        {
            // Nobody waits in the arena any more, so it does not lock
            if (arena->phase == ArenaPhase::Waiting)
            {
                arena->phase = ArenaPhase::Cleared;
            }
            return;
        }
        create_petrovych(world, *level);
        return;
    }
    // Pablo died and stands outside again
    if (arena->phase == ArenaPhase::Waiting && world.get<Petrovych>(entity).act != Act::Waiting)
    {
        clear_hazards(world, false);
        const Petrovych old = world.get<Petrovych>(entity);
        for (const Entity part : {old.sprite, old.dust, entity})
        {
            world.destroy(part);
        }
        create_petrovych(world, *level);
        return;
    }

    const float dt = world.resource<ember::core::Time>().fixed_delta.count();
    if (arena->phase == ArenaPhase::Locked && world.get<Petrovych>(entity).act == Act::Waiting)
    {
        Petrovych& boss = world.get<Petrovych>(entity);
        start(boss, Act::Resting);
        boss.length = first_rest;
        play_sound(world, gates_sound);
    }
    take_blows(world, entity, world.get<Player>(level->player));

    // A copy, because what he does creates entities, which can move the components
    Petrovych boss = world.get<Petrovych>(entity);
    const Vec2 from = world.get<Transform>(entity).position;
    Vec2 feet = from;
    Scene scene{.world = world,
                .level = *level,
                .plan = level->data.arena,
                .feet = feet,
                .target = world.get<Transform>(level->player).position,
                .dt = dt};
    act(scene, boss);
    boss.flash_left = std::max(0.0f, boss.flash_left - dt);
    boss.rain_left = std::max(0.0f, boss.rain_left - dt);
    world.get<Petrovych>(entity) = boss;
    world.get<Velocity>(entity).value = (feet - from) / dt;
    world.get<Animator>(boss.sprite).is_facing_left = boss.is_facing_left;
    world.get<ember::ecs::Sprite>(boss.sprite).tint = boss.flash_left > 0.0f ? hit_tint : white;

    if (boss.health > 0 && boss.act != Act::Waiting && boss.act != Act::Staggering)
    {
        // Narrower than his body, so that brushing past him is forgiven
        Vec2 size = body_size(boss);
        size.x *= 0.75f;
        hurt_in(world, level->player, standing_at(feet, size), feet - Vec2{0.0f, size.y / 2.0f});
    }
    move_cabbages(world, *level, dt);
    touch_cabbages(world, level->player);
    move_waves(world, *level, dt);
}

void shoot_petrovych(World& world)
{
    for (const OrbStruck& hit : world.resource<ember::core::EventBus>().read<OrbStruck>())
    {
        if (!world.is_alive(hit.target))
        {
            continue;
        }
        if (world.has<Petrovych>(hit.target))
        {
            take_damage(world, hit.target, tuning(world).shot_damage);
        }
        else if (world.has<Cabbage>(hit.target))
        {
            burst_cabbage(world, hit.target);
        }
    }
}

} // namespace game
