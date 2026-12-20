# hollow-knight-pablo

A 2D game built on [Ember](https://github.com/kyrylo-om/ember-engine). CMake downloads Ember
with FetchContent and follows its `main` branch, so every configure picks up the newest engine.

## Building

Ember needs GCC 16.2 or newer, CMake 4.2 and Ninja. Ember's development container has all of
them; run commands through Ember's `docker.sh` from this folder:

```sh
git clone https://github.com/kyrylo-om/ember-engine.git ../ember-engine   # once, anywhere
bash ../ember-engine/docker.sh cmake --preset debug
bash ../ember-engine/docker.sh cmake --build --preset debug
bash ../ember-engine/docker.sh build/debug/game/game
```

Inside the container `build/` is `build/docker/` on the host, so container builds and host
builds do not mix.

To build on the host instead, `g++-16 --version` must report 16.2 or newer; the March 2026
trunk snapshots fail to build Ember with "conflicting imported declaration" errors.

## Working on Ember at the same time

- Configuring fetches Ember's newest `main`. Add `-DFETCHCONTENT_UPDATES_DISCONNECTED=ON` to
  keep the downloaded copy, for example offline.
- To try engine changes before pushing them, point the build at a local checkout:
  `cmake --preset debug -DFETCHCONTENT_SOURCE_DIR_EMBER=/path/to/ember-engine`. The value
  stays in the build's cache; remove it with `-UFETCHCONTENT_SOURCE_DIR_EMBER`. A personal
  preset in `CMakeUserPresets.json` (ignored by git) is a good place for it. The container
  sees only this repository's folder, so there the checkout has to be inside it (for example
  an ignored `build/ember-engine`).

## Layout

```text
CMakeLists.txt      settings Ember requires, Ember itself, then the game
CMakePresets.json   debug and release builds with Ninja and g++-16
game/               the game executable and its sources
```
