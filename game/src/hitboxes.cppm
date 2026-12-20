// What can hurt, outlined in debug builds: in red what hurts Pablo (the thorns, the body and
// blows of Petrovych, his waves and cabbages), in blue what Pablo hurts enemies with (the
// hammer and the orbs of the gun). The systems that look for hits report the shapes they test,
// so a shape is shown exactly while it can hurt. They are drawn while the debug overlay is open
// and outlines its colliders. Release builds do not register the systems below, and then the
// reports are ignored.
export module game.hitboxes;

import ember.common;
import ember.ecs;

export namespace game
{

/// Who a hitbox hurts.
enum class Victim
{
    Pablo,
    Enemies,
};

/// How long a reported hitbox stays on the screen.
enum class HitboxTime
{
    /// Until the next fixed step: for the tests of `Stage::FixedUpdate`, made every step.
    Step,
    /// Until the next frame: for the tests of the other stages, made every frame.
    Frame,
    /// A moment: for a test made once, such as a shot leaving the barrel.
    Flash,
};

/// Reports a rectangle tested for hits.
void show_hitbox(ember::ecs::World& world, const ember::Rect& rect, Victim victim, HitboxTime time);
/// Reports a line from `from` to `to` and everything within `radius` of it. With a radius of
/// 0 it is a ray.
void show_hitbox(ember::ecs::World& world, ember::Vec2 from, ember::Vec2 to, float radius,
                 Victim victim, HitboxTime time);

/// Forgets the hitboxes of the last fixed step. `Stage::FixedUpdate`, before every system that
/// reports hitboxes.
void forget_step_hitboxes(ember::ecs::World& world);
/// Forgets the hitboxes of the last frame and the flashes that are over. `Stage::PreUpdate`.
void forget_frame_hitboxes(ember::ecs::World& world);
/// Draws the hitboxes over the world while the debug overlay outlines colliders.
/// `Stage::Render`, after the world and before the debug overlay.
void draw_hitboxes(ember::ecs::World& world);

} // namespace game
