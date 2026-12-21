# hollow-knight-pablo

A 2D action platformer about Pablo, a masked wanderer in a leaf cloak who carries a stone
hammer, built on [Ember](https://github.com/kyrylo-om/ember-engine). CMake downloads Ember
with FetchContent and follows its `main` branch, so every configure picks up the newest engine.

So far: a title screen with settings, two rooms, walking, jumping, dashing and swinging the
hammer. Walking out of one room leads to the other behind a sweep of bamboo stalks, and the
second room has an arena whose gates shut behind Pablo. In the air the swing is a spin: Pablo
curls into a ball around the hammer, and anything the ball touches, ground, walls or
thorns, throws him back up and keeps him spinning, so he can bounce from one to the next. Holding the swing on the ground charges a whirl: light
gathers into Pablo, he glows faintly while he keeps holding, and letting go swings the hammer
around him. G makes Pablo take a gun off his back; while he holds it he stands his ground,
and every press of the attack key fires a glowing orb that trails sparks and bursts into a
shower of them where it hits. The hammer throws sparks where it hits a surface and breaks grass
and bamboo to pieces, and a dash leaves a trail of leaf flecks. Thorns hurt Pablo; the third hit
kills him and he starts again. Behind the gates of the second room waits Petrovych, a hare with a
club.

| Key                  | Does                                                    |
|----------------------|---------------------------------------------------------|
| Arrows               | walk                                                    |
| Z                    | jump; hold for a higher jump                            |
| X                    | swing the hammer; in the air, spin and bounce           |
| X held, then let go  | on the ground: charge for half a second, then whirl     |
| C                    | dash; once per jump in the air                          |
| G                    | on the ground: take the gun out, or put it away         |
| X with the gun out   | fire; every shot costs soul                             |
| D                    | on the ground: take the gun out for one shot of soul    |
| A held               | on the ground: turn soul into health, one at a time     |
| Escape               | pause; in the menu, go back                             |
| F11                  | switch between fullscreen and a window                  |
| F5 (debug)           | read `assets/` again (also happens on its own)          |
| key left of 1 (debug)| Ember's debug overlay                                   |

Every blow of the hammer that hurts an enemy gathers soul into the vessel in the top-left corner.
A shot costs a third of a full vessel, and so does a health that holding A brings back, which
takes a little under a second of standing still.

The menu is used with the arrows or W/S, Enter, Space or Z to confirm, left and right to
change a setting, and Escape or Backspace to go back; the mouse works too. The game starts in
fullscreen. The settings are kept in `~/.config/pablo/settings.json` (or under
`$XDG_CONFIG_HOME`); deleting the file restores the defaults.

## Building and running

The quickest way is `./run.sh`: it builds the release preset and starts the game.
`./run.sh debug` builds the debug preset instead, and `./run.sh --update` downloads Ember's
newest `main` first. It compiles with whatever is available: `g++-16` 16.2 or newer on this
system, the Distrobox container `ember` described below, or Docker with the image from
`docker/Dockerfile` (built the first time, which takes several minutes). Docker builds go to
`build/docker/`. The number of parallel compile jobs follows the free memory; set `JOBS` to
choose it. The sections below do the same steps by hand.

Building the game needs GCC 16.2 or newer, CMake 4.2 and Ninja. Few systems have that compiler
yet, so the usual way is to compile in a [Distrobox](https://distrobox.it) container that has
all three, made from [docker/Dockerfile](docker/Dockerfile). It needs Linux on x86-64 with
Docker and Distrobox, and internet access the first time. The container is only for compiling:
the game it builds runs directly on your system.

### Build in the container (recommended)

Once, get the repository, build the image (this takes several minutes) and create the
container:

```sh
git clone https://github.com/kyrylo-om/hollow-knight-pablo.git
cd hollow-knight-pablo
docker build -t pablo-dev:gcc16 docker
distrobox create --name ember --image pablo-dev:gcc16
```

Distrobox uses Podman when it is installed, and Podman does not see images built by Docker.
In that case build the image with `podman build` instead, or set `container_manager="docker"`
in `~/.config/distrobox/distrobox.conf`.

Then build and run, from this folder:

```sh
distrobox enter ember -- cmake --preset debug          # configure
distrobox enter ember -- cmake --build --preset debug  # build
build/debug/bin/game                                   # run
```

- **Configure** creates `build/debug/` and downloads Ember's newest `main`. The first
  `distrobox enter` also sets up the container, which takes a minute.
- **Build** compiles Ember's modules and the game. After you change code or a file in
  `assets/`, only this step is needed.
- **Run** starts the game on your system, outside the container.

`distrobox enter ember` without a command opens a shell in the container, where the same
commands work without the prefix. The container shares your home folder and its paths, so
`build/` is the same folder inside and outside, and paths in errors and in
`compile_commands.json` are valid on both sides. If `build/debug/` was configured outside the
container before, configure it again once inside: `cmake --preset debug --fresh`.

The C++ library of GCC 16 is linked into the game, so it does not depend on your system's
compiler. It needs glibc 2.38 or newer (Ubuntu 24.04, Debian 13, Fedora 39 and later), X11 or
XWayland, and OpenGL. The same binary can be copied to another such machine and run there.

When `docker/` changes, for example when Ember starts to need a newer compiler, build the image
again, then replace the container: `distrobox rm ember` and the `distrobox create` above.

### Debug and release

| Preset    | Game                      | What it is like                                              |
|-----------|---------------------------|--------------------------------------------------------------|
| `debug`   | `build/debug/bin/game`    | Reloads `assets/` from disk while running, debug overlay, F5 |
| `release` | `build/release/bin/game`  | Optimized; uses only the assets embedded at build time       |

For a release build, replace `debug` with `release` in all three commands. Every build embeds
`assets/`, so the binary runs from any folder, and a release build is the one to give to others.

### Build on the host

If `g++-16 --version` reports 16.2 or newer, the same three commands work without the
`distrobox enter ember --` prefix. The March 2026 trunk snapshots (16.0.1) fail to build Ember
with "conflicting imported declaration" errors. Editors that support CMake presets, such as VS
Code with CMake Tools, offer `debug` and `release` too.

## Working on Ember at the same time

- Configuring fetches Ember's newest `main`. Add `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON` to
  keep the downloaded copy, for example offline.
- To try engine changes before pushing them, point the build at a local checkout:
  `cmake --preset debug -DFETCHCONTENT_SOURCE_DIR_EMBER=/path/to/ember-engine`. The value
  stays in the build's cache; remove it with `-UFETCHCONTENT_SOURCE_DIR_EMBER`. A personal
  preset in `CMakeUserPresets.json` (ignored by git) is a good place for it.

## Art and the asset pipeline

```text
art/pablo/run/01.png …     frames, one folder per animation     edited by artists
art/pablo/sprite.json      pivot, fps, looping per animation    edited by artists
        │  python3 tools/pack_sprites.py   (or --watch)
        ▼
assets/sprites/pablo.png   one sprite sheet, borders trimmed    generated, committed
assets/sprites/pablo.json  frame rectangles, pivots, animations generated, committed
        │  build: every file in assets/ is embedded with #embed
        ▼
the game                   debug builds also read assets/ from disk and reload on change
```

**Artists work on single frames, the game uses sprite sheets.** A frame per file works with any
drawing program (Aseprite exports one folder per tag with `--split-tags`), shows clean diffs
and lets one animation be redrawn without touching the others. The packer turns them into one
texture per character, which the GPU draws from without switching textures.

**The loop while drawing:** run `python3 tools/pack_sprites.py --watch` and a debug build of the
game side by side. Saving a frame repacks the sheet, and the game picks up the new sheet within
half a second, without restarting. The same works for `assets/levels/*.json` (the room is built
again) and `assets/config/pablo.json` (movement tuning: jump height, gravity, speeds).

Rules:

- Frames face **right**; the game mirrors them. Draw on any canvas size; transparent borders
  are trimmed, so a generous canvas costs nothing.
- The **pivot** in `sprite.json` is the point that sits on the character's feet, in frame
  pixels. Keep it in the same place on every frame of a character, or he will jitter.
- Draw at **final size**: one pixel of art is one pixel on a 1600×900 screen. Ember draws
  textures without smoothing, so scaling art up or down makes it jagged. Fullscreen shows the
  same view scaled to the monitor: ×1.6 on 2560×1440, ×1.2 on 1920×1080.
- Never edit `assets/sprites/` by hand; edit `art/` and repack. `tools/pack_sprites.py
  --check` fails if they are out of step, for CI.
- A new animation needs a folder, an entry in `sprite.json`, and code that plays it by name
  (`Animator::play("name")`); timing and frame order need no code.
- Files in `assets/` whose names start with `.` or `_` are not embedded.

The menu font is EB Garamond, under the SIL Open Font License; its license is
`assets/fonts/EBGaramond-OFL.txt`, which must stay next to it.

The tools need Python with Pillow (`pip install pillow`). They run on the host; the game build
does not need Python.

### Pablo's animations

| Animation                 | Played by the game                                             |
|---------------------------|----------------------------------------------------------------|
| `idle`, `run`             | standing and walking                                           |
| `run_start`, `run_stop`   | between them: the hammer goes to the shoulder and back         |
| `jump_start`              | jumping while the hammer is on the ground                      |
| `jump`                    | in the air; the frame follows the vertical speed, not the time |
| `fall`, `land`            | falling fast, landing                                          |
| `dash`, `attack`          | dash and hammer swing from the ground                          |
| `dash_shoulder`, `attack_shoulder` | the same with the hammer on the shoulder              |
| `air_ready`               | falling after a dash or swing: the hammer goes to the shoulder |
| `spin_start`, `spin`, `spin_end` | swing in the air: winding up, the ball (looped), unrolling |
| `whirl`                   | the charged attack: the hammer swings around him (looped)      |
| `gun_draw`, `gun_away`    | taking the gun off his back and putting it back                |
| `gun_idle`, `gun_fire`    | aiming the gun, and a shot with its flame, recoil and smoke    |
| `hurt`, `death`           | touching thorns                                                |

### Platforms

A solid in a level file can name a picture from `art/platforms/`; without one it is plain stone:

```json
{"x": 1920, "y": 450, "width": 300, "height": 64, "platform": "bridge_300"}
```

The numbers in a name are the size the picture is drawn for: `earth_260x120` is 260 wide and 120
high. The test room uses one family, drawn in the same manner: `bridge_*` are stalks tied with
vines, 64 high (`bridge_520` is 522 wide), `earth_*` is mossy ground and `stone_120x90` a low
block. Do not mix them with the older families `thin_*`, `bound_*`, `posts_*` and `rock_*` in one
room: those have harder lines. With a width alone, `thin_*`, `bound_*` and `hanging_*` are 56
high, `thick_*` are 100 and `mushroom_140` is 40. The ropes of `bridge_hanging_180` and
`hanging_180` reach a ceiling 336 above the platform. A picture of another size is a new folder
in `art/platforms/` with an entry in its `sprite.json`; the pivot is the top-left corner of the
solid. `art/bamboo/` has loose parts to put one together from: ends, middles that repeat without
a seam and pillars.

### Exits and arenas

`exits` of a level file connect rooms. `assets/levels/test_room.json` and
`assets/levels/boss_room.json` lead to each other:

```json
{"name": "east", "x": 2550, "y": 400, "width": 200, "height": 320,
 "arrive_x": 2430, "arrive_y": 720, "level": "levels/boss_room.json", "entry": "west"}
```

- `x`, `y`, `width`, `height`: Pablo leaves when he walks into this area. It starts just inside the
  `bounds` and reaches past them. The ground has to go on there too; that part is out of sight, so
  a solid without a picture will do, 2 lower than the ground so that he does not catch on the seam.
- `arrive_x`, `arrive_y`: where his feet stop after he comes in here. He also appears here again
  when he dies in this room.
- `level`, `entry`: the file of the other room and the `name` of the exit there.

`arena` makes a part of the room lock:

```json
"arena": {
    "area": {"x": 870, "y": 144, "width": 1626, "height": 816},
    "gates": [{"x": 800, "y": 700, "width": 64, "height": 260, "platform": "gate_64x260"}],
    "hold_time": 0,
    "boss_x": 1900
}
```

The gates are given as they stand when shut; they come out of the ground. They shut when Pablo is
well inside the `area`, and the camera stays with him, with the gates
in sight. `hold_time` is the seconds until they open by
themselves; with 0 they stay shut until the game calls `clear_arena`. If he dies, he appears at the
entrance and the gates open again. `boss_x` is where Petrovych stands when Pablo comes in; a room
without it has no boss.

### Petrovych

Petrovych sleeps in the arena of the boss room and wakes when the gates shut. At first he leaps at
Pablo and smashes the club down where he lands, or hops closer. At half of his health he roars and
goes into a rage: he swings the club around him, smashes the ground twice, sends a wave of stones
along the floor, claws at Pablo when he is close, throws a thorny cabbage and calls a rain of
cabbages from above. The hammer and the orbs of the gun hurt him and burst the cabbages; after
enough blows in the rage he staggers for a moment. When he falls, the gates open and he does not
come back. If Pablo dies, Petrovych waits at full health again. When the gates shut, the title
of Petrovych appears in the bottom-right corner for a few seconds. While he fights, his name and
the bar of his health are at the bottom of the screen; Pablo's health is the row of masks under the
vessel in the top-left corner; `tools/art/generate_hud.py` draws them into `art/hud/`. Debug builds
write the health of every enemy above it, and while the debug overlay is open they outline in red
what hurts Pablo (thorns, the body and blows of Petrovych, waves, cabbages) and in blue what he
hits with (the hammer, the shots of the gun).

`assets/config/petrovych.json` holds his health, the damage of every blow of Pablo's, the rests
between his attacks and the distances of his jumps. A debug build reloads it while the game runs.

`art/transition/` has the stalks and leaves that cover the screen between two rooms.

### Backgrounds

The list `backgrounds` of a level file names pictures in `assets/backgrounds/`, from back to front:

```json
{"name": "forest_bamboo", "depth": 0.4},
{"name": "forest_front", "depth": 1.3}
```

`depth` is how fast a layer moves compared to the room: 0 stays still on the screen, and layers
from 1 up are in front of Pablo. A layer is centered on the `bounds` of the room. To cover the
screen everywhere, it has to be at least 1600 + `depth` × (width of the room − 1600) wide and
900 + `depth` × (height of the room − 900) high. Screens that are not 16:9 show more of the room,
up to 1780×1000 (`largest_view` in `game/src/screen.cppm`); the `bamboo_*` pictures are large
enough for that in a room of 2560×1080. Layers behind the room are paler and have less
contrast than platforms, so that nobody tries to jump on them.

### Decorations

Moss, leaves, vines, mushrooms and the like are pictures of their own in `art/overlays/`. The list
`decorations` of a level file puts them anywhere in the room; nothing collides with them:

```json
{"name": "moss_medium", "x": 950, "y": 681},
{"name": "roots", "x": 640, "y": 850, "depth": "Behind"},
{"name": "grass", "x": 500, "y": 963, "depth": "InFront", "is_flipped": true}
```

- `x`, `y`: the point a plant grows from, moss and leaves lie on, or a vine, a root or a lantern
  hangs from; the centre of `lichen` and the ropes.
- `depth`: `Behind` the platforms, `OnPlatform` (the default) or `InFront` of Pablo. At the same
  depth, later decorations cover earlier ones.
- `is_flipped`: mirrors the picture.

| Use                | Names                                                                  |
| ------------------ | ---------------------------------------------------------------------- |
| on top of a platform | `moss_long`, `moss_medium`, `moss_small`, `moss_corner_left`, `moss_corner_right`, `leaves_long`, `leaves_medium`, `leaves_small` |
| growing            | `grass`, `grass_tall`, `flowers`, `fern`, `mushrooms`, `mushrooms_pale`, `sprout`, `glow_sprouts`, `bamboo_shoot`, `bamboo_shoots`, `bamboo_small`, `bamboo_young`, `bamboo_thin`, `bamboo_clump` |
| standing           | `post_tall`, `post_short`, `bamboo_stumps`, `bamboo_bundle`, `bamboo_fence` |
| hanging            | `vine_a`, `vine_b`, `vine_c`, `vine_short`, `vine_long`, `roots`, `roots_mossy`, `lantern`, `garland`, `bamboo_chimes`, `stone_lantern`           |
| on the bamboo      | `lichen`, `leaves_pair`, `rope_cross`, `rope_bow`, `lashing_56`, `lashing_100`                                      |

Plants break under the hammer and the shots of the gun: bamboo, grass, sprouts. A decoration is a plant if `art/overlays/` also
has a picture of what is left of it, named with `_cut` at the end, such as `grass_cut`. What flies
off is in `art/debris/`; how many pieces a plant gives is in `pieces_of_plants` in
`game/src/plants.cpp`, and one that is not listed there gives a few leaves. Broken plants are whole
again the next time Pablo enters the room.

A debug build shows the room again as soon as the level file is saved, so decorations can be moved
while the game runs.

### Redrawing Pablo

`tools/art/generate_pablo.py` draws all of these frames and the sparks in `art/impact/`. It cuts
the mask and the hammer out of `tools/art/pablo_sheet.jpg` and draws the rest in the poses listed
in `tools/art/pablo_poses.py`. To change a movement, edit its poses, then draw and pack it:

```sh
pip install opencv-python-headless numpy scipy
python3 tools/art/generate_pablo.py --only run,jump   # without --only: every animation
python3 tools/pack_sprites.py
```

The script replaces the frames of the animations it draws, so leave out the ones edited by hand.

The spin in the air, the whirl and the gun are not drawn by it: `tools/art/cut_drawings.py`
cuts their frames out of the drawings in `tools/art/pablo_spin_sheet.jpg`,
`pablo_whirl_sheet.jpg`, `pablo_gun_draw_sheet.jpg` and `pablo_gun_fire_sheet.jpg`, takes out
the grey background, scales them to Pablo's size and places them on his canvas. The gun's
frames have a larger canvas, for the flame and the smoke, and their own pivot in
`art/pablo/sprite.json`. The drawings of the gun sheets touch each other, so each is grown from
its mask; the list of sheets at the top of the script says which drawing is which animation.
It needs NumPy, SciPy and Pillow:

```sh
python3 tools/art/cut_drawings.py                 # or --only gun_fire
python3 tools/pack_sprites.py
```

### The title screen and Petrovych

`tools/art/generate_title.py` makes `art/title/`: the painting behind the title screen from
`tools/art/title_background.webp`, with the menu painted in it removed, Pablo's mask that marks
the chosen item and the mist that drifts over the painting.

Petrovych, the hare at the end of the game, and his cabbage are cut out of the sheets in
`tools/art/` by `tools/art/cut_petrovych.py`, which lists the cells of every animation. It moves
each frame so that his back foot always stands on the pivot.

```sh
pip install opencv-python-headless numpy
python3 tools/art/generate_title.py
python3 tools/art/cut_petrovych.py
python3 tools/pack_sprites.py
```

## Code

```text
game/src/assets.cppm    embedded files, the live assets/ folder in debug builds, AssetVersion
game/src/sprites.cppm   sprite sheets, Animator, sprites that follow physics bodies smoothly
game/src/player.cppm    Pablo: input, movement, dash, hammer swing, spin, whirl, gun, animations
game/src/plants.cppm    plants that break under the hammer and the gun, and their pieces
game/src/effects.cppm   hammer sparks and other one-time animations, dash and charge particles
game/src/level.cppm     the room from a level file, exits, background, spores, camera
game/src/transition.cppm  the way from room to room behind the bamboo stalks
game/src/arena.cppm     the arena that locks Pablo in, and its gates
game/src/petrovych.cppm Petrovych: his attacks, cabbages, ground waves and how he is hurt
game/src/hud.cppm       Pablo's masks, the health bar of the boss, enemy health in debug builds
game/src/hitboxes.cppm  debug outlines of what hurts Pablo (red) and what he hits with (blue)
game/src/screen.cppm    how the 1600×900 view and the menus fit the window, snapping to screen pixels,
                        sprite frames drawn on the menu page
game/src/settings.cppm  fullscreen and volume, kept in the user's configuration folder
game/src/menu.cppm      title screen, pause menu, settings and controls pages, fades
game/src/title.cppm     the scene behind the title screen
game/src/main.cpp       plugins and the order of the systems
```

Anything built from asset files keeps the `AssetVersion` it was built from and builds again
when it changes; that is all hot reloading needs. Movement runs in the fixed physics step, and
sprites are drawn between the last two steps, so it is smooth on any monitor. On the title
screen and in the pause menu the world stands still: `main.cpp` wraps the systems of the game
in `while_playing` or `unless_paused`, and the physics bodies are held in place.

## Layout

```text
CMakeLists.txt      settings Ember requires, Ember itself, then the game
CMakePresets.json   debug and release builds with Ninja and g++-16
docker/             the image of the build container: compiler and tools
art/                source art: frames per animation and their sprite.json
assets/             what the game loads: sprite sheets, levels, tuning; all embedded
tools/              sprite packer and the script that draws the frames of Pablo
run.sh              builds the game and starts it
game/               the game executable and its sources
```
