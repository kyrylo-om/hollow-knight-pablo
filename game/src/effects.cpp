module game.effects;

import ember.common;
import ember.core;
import ember.ecs;
import ember.render;
import game.player;
import game.sprites;
import std;

namespace game
{
namespace
{

using ember::Vec2;
using ember::ecs::Entity;
using ember::ecs::Transform;
using ember::ecs::World;

// Behind Pablo, so that sparks from a wall next to him do not cover his face
constexpr int effect_layer = ember::render::layer::world - 1;

Vec2 rotated(Vec2 v, float angle)
{
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

void spawn_hammer_effects(World& world)
{
    for (const HammerStruck& hit : world.resource<ember::core::EventBus>().read<HammerStruck>())
    {
        const Entity effect = world.create();
        // The frames are drawn for the ground, whose normal points up
        const float rotation =
            std::atan2(hit.normal.y, hit.normal.x) + std::numbers::pi_v<float> / 2.0f;
        world.add<Transform>(effect, {.position = hit.point, .rotation = rotation});
        world.add<ember::ecs::Sprite>(effect, {.layer = effect_layer});
        world.add<Animator>(effect, {.atlas = "impact", .animation = "strike"});
        world.add<Effect>(effect, {.point = hit.point});
    }
}

void place_effects(World& world)
{
    const SpriteAtlases* atlases = world.try_resource<SpriteAtlases>();
    if (atlases == nullptr)
    {
        return;
    }
    std::vector<Entity> finished;
    for (auto [entity, effect, animator, transform] :
         world.view<const Effect, const Animator, Transform>())
    {
        const SpriteAtlas* atlas = atlases->find(animator.atlas);
        // Without its sheet an effect would never end
        if (animator.is_finished || atlas == nullptr || animator.frame < 0)
        {
            finished.push_back(entity);
            continue;
        }
        const AtlasFrame& frame = atlas->file.frames[static_cast<std::size_t>(animator.frame)];
        const Vec2 to_center{frame.width / 2.0f - frame.pivot_x,
                             frame.height / 2.0f - frame.pivot_y};
        transform.position = effect.point + rotated(to_center, transform.rotation);
    }
    for (const Entity entity : finished)
    {
        world.destroy(entity);
    }
}

} // namespace game
