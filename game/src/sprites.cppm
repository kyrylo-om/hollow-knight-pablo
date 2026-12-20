// Animated sprites from the sprite sheets that tools/pack_sprites.py makes from art/.
//
// assets/sprites/<name>.png holds the frames and assets/sprites/<name>.json says where each
// frame is, where its pivot is and which frames make up each animation. An entity plays them
// with an `Animator` next to its `Sprite`; the game only names the animation to play.
//
// A sprite can also follow a physics body with a `SpriteAnchor`: the pivot of the current
// frame (for a character, the feet) is placed on a point of the body, drawn between the last
// two physics steps so movement stays smooth at any frame rate.
export module game.sprites;

import ember.common;
import ember.ecs;
import std;

export namespace game
{

/// A frame of a sprite sheet in pixels: its place in the texture and its pivot, relative to
/// the frame's top-left corner. The names match the JSON that tools/pack_sprites.py writes.
struct AtlasFrame
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float pivot_x = 0.0f;
    float pivot_y = 0.0f;
};

/// An animation: indices into `AtlasFile::frames` and how long each one shows, in seconds.
struct AtlasAnimation
{
    std::string name;
    std::vector<int> frames;
    std::vector<float> durations;
    /// A looping animation starts over; another one stays on its last frame.
    bool is_looping = true;
};

/// Contents of assets/sprites/<name>.json.
struct AtlasFile
{
    /// Name of the sheet image in the asset catalog.
    std::string texture;
    std::vector<AtlasFrame> frames;
    std::vector<AtlasAnimation> animations;
};

/// A sprite sheet ready to draw from.
struct SpriteAtlas
{
    /// File name without folder and extension: "pablo" for sprites/pablo.json.
    std::string name;
    AtlasFile file;
    ember::Handle<ember::Texture> texture{};

    /// The animation with this name, or null.
    const AtlasAnimation* find_animation(std::string_view animation) const;
};

/// Every sprite sheet in assets/sprites/. Loaded by `load_sprite_atlases`.
struct SpriteAtlases
{
    std::vector<SpriteAtlas> atlases;
    /// `AssetVersion` the sheets were loaded from.
    int version = -1;

    /// The sheet with this name, or null.
    const SpriteAtlas* find(std::string_view name) const;
};

/// Plays animations of a sprite sheet on the `Sprite` of its entity.
struct Animator
{
    /// Name of the sprite sheet, such as "pablo".
    std::string atlas;
    /// Name of the animation that plays.
    std::string animation;
    /// Seconds since the animation started.
    float time = 0.0f;
    /// Playback speed; 1 is the speed the frames were made for.
    float speed = 1.0f;
    /// Whether the image is mirrored. Sprite sheets face right.
    bool is_facing_left = false;
    /// From 0 to 1: shows this part of the animation instead of playing it by time, for
    /// animations that follow something else, such as the speed of a jump. Negative: plays.
    float progress = -1.0f;
    /// Whether an animation that does not loop has reached its last frame.
    bool is_finished = false;
    /// Index of the frame on show into `AtlasFile::frames`, or -1 before the first update.
    int frame = -1;

    /// Switches to another animation, from its start. Does nothing if it plays already, so
    /// it can be called every frame.
    void play(std::string_view name);
    /// Plays the animation from its start, even if it plays already.
    void restart(std::string_view name);
};

/// Places the sprite of its entity so that the pivot of its current frame is on a point of
/// another entity, usually a physics body.
struct SpriteAnchor
{
    /// The entity followed.
    ember::ecs::Entity body{};
    /// The point relative to the position of the body, such as its feet.
    ember::Vec2 offset{};
};

/// Positions of a physics body after the last two fixed steps, so that it can be drawn
/// between them. Set both to the starting position when the body is created.
struct Interpolated
{
    ember::Vec2 previous{};
    ember::Vec2 current{};
};

/// Where an entity is drawn: between its last two physics positions if it is `Interpolated`,
/// otherwise its `Transform` position.
ember::Vec2 drawn_position(const ember::ecs::World& world, ember::ecs::Entity entity);

/// Loads the sprite sheets again whenever the asset files change. `Stage::PreUpdate`.
void load_sprite_atlases(ember::ecs::World& world);
/// Remembers the positions of `Interpolated` bodies. `Stage::FixedUpdate`, after physics.
void record_body_positions(ember::ecs::World& world);
/// Advances animations and shows their current frames. `Stage::PostUpdate`.
void animate_sprites(ember::ecs::World& world);
/// Moves anchored sprites to their bodies. `Stage::PostUpdate`, after `animate_sprites`.
void place_anchored_sprites(ember::ecs::World& world);

} // namespace game
