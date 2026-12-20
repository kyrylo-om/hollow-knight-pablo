// The room Pablo is in, and the camera that follows him.
//
// A level is a JSON file in assets/levels/: the background, the solid blocks, the decorations
// over them, where Pablo starts and the area the camera may show. Debug builds build the room
// again whenever the file changes, so a room can be laid out while the game runs. Blocks
// without a picture are drawn as plain shapes.
export module game.level;

import ember.ecs;
import std;

export namespace game
{

/// A rectangle of the level in world units: top-left corner and size. y points down.
struct Block
{
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    /// For solids: the animation of the "platforms" sprite sheet that shows the block, with its
    /// pivot on the top-left corner. Empty for plain stone.
    std::string platform;
};

/// What a decoration is drawn over.
enum class DecorationDepth
{
    /// Behind the platforms, such as roots that hang from under one.
    Behind,
    /// On the platforms, behind Pablo.
    OnPlatform,
    /// In front of Pablo, such as grass that he walks through.
    InFront,
};

/// A picture over the room that nothing collides with, such as moss on a platform.
struct Decoration
{
    /// The animation of the "overlays" sprite sheet to show.
    std::string name;
    /// Where the pivot of the picture is: the point it grows from, lies on or hangs from.
    float x = 0.0f;
    float y = 0.0f;
    DecorationDepth depth = DecorationDepth::OnPlatform;
    /// Whether the picture is mirrored.
    bool is_flipped = false;
};

/// One picture of the background or foreground that moves slower or faster than the room.
struct BackgroundLayer
{
    /// File name in assets/backgrounds/ without the extension.
    std::string name;
    /// `ember::ecs::Parallax::depth`: 0 stays still on the screen, values below 1 are behind
    /// the room, larger ones in front of Pablo. The picture is centered on the bounds of the
    /// level, so it has to be as large as the view plus `depth` times the way the camera can go.
    float depth = 0.5f;
};

/// Contents of a level file.
struct LevelFile
{
    /// Where Pablo's feet are when he appears.
    float spawn_x = 0.0f;
    float spawn_y = 0.0f;
    /// The part of the world the camera may show.
    Block bounds{};
    /// Pictures behind and in front of the room. Later ones cover earlier ones.
    std::vector<BackgroundLayer> backgrounds;
    /// Ground, walls and platforms.
    std::vector<Block> solids;
    /// Pictures over the solids. At the same depth, later ones cover earlier ones.
    std::vector<Decoration> decorations;
    /// Areas full of thorns, which hurt Pablo when he touches them.
    std::vector<Block> thorns;
    /// Drifting glowing spores, for atmosphere.
    int wisp_count = 14;
};

/// The level being played.
struct Level
{
    /// Name of the level file in the asset catalog.
    std::string file = "levels/test_room.json";
    LevelFile data{};
    /// Entities made from the file, destroyed when it is built again.
    std::vector<ember::ecs::Entity> entities;
    /// The player's body. It survives rebuilding the level, so he stays where he is.
    ember::ecs::Entity player{};
    /// `AssetVersion` the level was built from.
    int version = -1;
};

/// Creates the camera. `Stage::Startup`.
void create_camera(ember::ecs::World& world);
/// Builds the level again whenever the asset files change, and creates Pablo the first time.
/// `Stage::PreUpdate`.
void build_level(ember::ecs::World& world);
/// Hurts Pablo when he touches thorns. `Stage::FixedUpdate`, after physics.
void touch_thorns(ember::ecs::World& world);
/// Moves the spore wisps. `Stage::Update`.
void drift_wisps(ember::ecs::World& world);
/// Moves the camera after Pablo. `Stage::PostUpdate`, after the sprites are placed.
void follow_player(ember::ecs::World& world);
/// Queues the shapes of the level: thorns and solids without a picture.
/// `Stage::PostUpdate`, after the camera.
void draw_level(ember::ecs::World& world);

} // namespace game
