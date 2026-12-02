# League-Soccer (Gameplay Football)

[![CI](https://github.com/awest813/League-Soccer/actions/workflows/ci.yml/badge.svg)](https://github.com/awest813/League-Soccer/actions/workflows/ci.yml)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue)](CMakeLists.txt)
[![CMake](https://img.shields.io/badge/CMake-3.14%2B-blue)](CMakeLists.txt)
[![License](https://img.shields.io/badge/License-Apache--2.0-blue)](LICENSE)
[![Platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-black)](README.md)

**League-Soccer** is a fully featured, open-source football (soccer) game —
a 3D match engine, tactical AI, and deep management/career modes — rebuilt
from the archaeology of the discontinued
[GameplayFootball](https://github.com/BazkieBumpercar/GameplayFootball) project.

The engine's lineage runs through [Google Research Football](https://github.com/google-research/football)
(Google Brain's RL environment, which modernised the libraries but kept only
the physics core). This project merges those modern upstream improvements with
years of community contributions to restore and expand everything Google
stripped out — the menus, audio, full gameplay, and beyond.

> **tl;dr** — a modern, playable football game you can build on Linux, macOS,
> and Windows with one command, featuring full single matches plus a
> season-long career mode.

---

## Table of Contents

- [Highlights](#highlights)
- [Game Modes](#game-modes)
- [Features](#features)
- [Screenshots](#screenshots)
- [Platform Support](#platform-support)
- [Getting the Code](#getting-the-code)
- [Building & Running](#building--running)
  - [Linux](#linux)
  - [macOS](#macos)
  - [Windows](#windows)
  - [Docker](#docker)
  - [NixOS](#nixos)
- [Controls](#controls)
- [Configuration & Assets](#configuration--assets)
- [Testing](#testing)
- [Project Structure](#project-structure)
- [Development](#development)
- [Roadmap & Contributing](#roadmap--contributing)
- [Acknowledgements](#acknowledgements)
- [License](#license)

---

## Highlights

- **⚽ 3D match engine** — 22 players, custom ball physics (spin, bounce, wind),
  a tactical AI referee, and full-time match simulation with offside, fouls,
  set pieces, and statistics.
- **🎮 Keyboard + gamepad** — remappable controls for up to two players,
  with gamepad calibration and mapping.
- **🧠 Real football AI** — zone pressure and counter-attack tactics, per-player
  roles, velocity/stamina state machine, and dynamic team AI controllers.
- **🛠️ Deep management modes** — run a club as Owner/GM or Coach across
  transfer markets, contracts, drafts, scouting, youth academies, staff,
  facilities, and press conferences.
- **🔁 Replay system** — record and play back any match.
- **📊 Live statistics** — shots, possession, pass accuracy, and more.
- **🌍 5 languages** — English, Spanish, French, German, and Portuguese.
- **🗄️ SQLite persistence** — matches, leagues, and careers save across
  seasons.

---

## Game Modes

| Mode | What you do |
|------|-------------|
| **Quick Match** | Pick two teams and play a full match now. |
| **League** | Compete across a season — calendars, standings, inbox, transfers, contracts, and club management. |
| **Career (Owner/GM)** | Run the club: recruitment, contracts, finances, staff, sponsors, and stadium upgrades, with optional hands-on team control. |
| **Career (Coach)** | Lead the team through tactics, lineups, training, and matchday decisions. |
| **Career (Player)** | Develop a footballer through individual training; dedicated single-player match control is still in development. |
| **Custom League** | Define your own teams, divisions, and rules; expand or contract the league structure. |

All three careers share Overview, Team, Competitions, Inbox, and Save navigation.
The role workspace is Club Office for Owner/GM, Coaching for Coach, and My Pro
for Player. Tools follow your responsibilities; My Pro shows personal development,
contract details, and transfer requests.

Career progress persists across seasons — promote youth talent from the
academy, scout hidden gems, trade in the transfer market and draft, negotiate
contracts, and watch team morale and chemistry shape on-pitch performance.

---

## Features

### On the pitch
- Full 90-minute match simulation with a playable match clock and stoppage time.
- Custom `BallPhysics` — trajectory, spin, bounce, and weather/wind effects.
- Per-player AI with sprint/stamina fatigue and substitutions/injuries.
- Referee and officials — offside lines, fouls, and set-piece routines
  (editable free-kick / corner editor).
- Replay and post-match highlights with full match history.

### The club & world
- SQLite-backed save system for matches, leagues, and multi-season careers.
- Transfer market with AI bidding, negotiation, loans, and free agency.
- Annual draft, scouting network, youth academy, and player development.
- Staff management and facility upgrades that affect performance.
- Dynamic league expansion / relegation and custom league creation.

### Presentation & tech
- Modern dark sports-themed UI with a vertical main menu and centered HUD.
- 3D stadium rendering via OpenGL shaders — normal mapping, ambient
  occlusion, and widescreen (16:9 / 21:9) camera presets.
- Spatial audio via OpenAL with a crowd that reacts to chances and goals.
- HiDPI / Retina support and an in-game resolution selector.
- Modular, testable C++17 codebase with target-based CMake.

---

## Screenshots

> Screenshots coming soon. In the meantime, run the game yourself — building
> takes only minutes (see [Building & Running](#building--running)).

---

## Platform Support

| Platform | Builds | Runs | Notes |
|----------|:------:|:----:|-------|
| **Linux** | ✅ | ✅ | Debian/Ubuntu/Mint, Fedora/RHEL, Arch/Manjaro, openSUSE, Void (glibc and musl), Alpine, Gentoo, NixOS + Docker — one-command `./build.sh` |
| **macOS** | ✅ | ✅ | Homebrew deps (system OpenAL); CI builds, tests and packages a self-contained `.app` on macOS 15 |
| **Windows** | ✅ | ✅ | MSVC + vcpkg, with a runnable release artifact from CI |

CI builds and tests all three platforms on every push and pull request,
including Void Linux glibc and musl containers.

---

## Getting the Code

```bash
git clone https://github.com/awest813/League-Soccer.git
cd League-Soccer
```

---

## Building & Running

### Linux

The quickest path is the two helper scripts — they install the right
dependencies for your distro, configure, and build:

```bash
./build.sh          # installs deps (auto-detects your package manager) + builds
./run.sh            # launches the game
```

`build.sh` options: `--release`, `--debug`, `--clean`, `--no-deps` (skip the
dependency step), `--jobs N`. Run `./build.sh --help` for the full list.
Dependencies are detected automatically (via `/etc/os-release`) for
**Debian/Ubuntu/Mint/Devuan**, **Fedora/RHEL**, **Arch/Manjaro**, **openSUSE**,
**Void**, **Alpine**, and **Gentoo**; on other distros see the
[manual steps](#proving-manual-build) below.

**Void Linux** (glibc or musl) works the same way: `./build.sh` installs the
packages with `xbps-install` (updating xbps itself first, which a fresh
install needs) and builds. Void has no `xvfb-run`; the smoke tests start
`Xvfb` themselves. On musl the game asks for glibc-sized thread stacks, so
it behaves the same on both. CI builds both variants with
`scripts/ci_void_linux.sh`.

**NixOS** is declarative — use the ready-made dev-shell instead of installing
system packages:

```bash
nix develop      # or: nix-shell
./build.sh --no-deps
```

<a name="proving-manual-build"></a>
<details>
<summary>Manual build (advanced)</summary>

```bash
# Install dependencies yourself, or auto-detect your distro:
bash scripts/setup_linux_deps.sh          # also supports --minimal / --with-tools

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

# Assets (media/, databases/, locale/, football.config) are copied next to the
# binary by CMake POST_BUILD. For a manual/symlink install:
#   scripts/setup_assets.sh --build-dir build --symlink --force

(cd build && ./gameplayfootball)
```

</details>

### macOS

Install [Homebrew](https://brew.sh/), then use the same scripts as on Linux
(they work with the bash 3.2 that macOS ships):

```bash
./build.sh          # installs SDL2, Boost, SQLite and CMake via Homebrew, then builds
./run.sh            # launches the game
```

OpenAL comes with macOS, so Homebrew's `openal-soft` is not needed.

To build **Gameplay Football.app**, which runs on a Mac without Homebrew:

```bash
./build.sh --package                  # dist/macos/Gameplay Football.app + a .zip
# or, from an existing build:
./scripts/package_macos.sh --build-dir build --out-dir dist/macos --zip
```

The app carries its libraries in `Contents/Frameworks` and is signed ad hoc.
It keeps settings and saves in `~/Library/Application Support/Gameplay Football`,
so they survive updates. The app is not notarised: the first time, open it with
right-click → Open, or clear the download flag with
`xattr -dr com.apple.quarantine "Gameplay Football.app"`.

### Windows

**Prerequisites (one-time):**
- [Visual Studio 2022](https://visualstudio.microsoft.com/downloads/) — *Desktop development with C++* workload
- [Git](https://git-scm.com/download/win)
- [CMake](https://cmake.org/download/) — add to `PATH`

The helper scripts mirror the Linux experience: they bootstrap
[vcpkg](https://github.com/microsoft/vcpkg), install the dependencies in
[`vcpkg.json`](vcpkg.json), then build and run:

```powershell
# First run only — if PowerShell refuses to run the scripts, allow for this
# session:
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass

.\build.ps1          # bootstraps vcpkg + installs deps + builds (Release)
.\run.ps1            # launches the game
```

`build.ps1` options: `-DebugBuild`, `-Clean`, `-NoDeps`, `-Jobs N`,
`-VcpkgRoot <path>`, `-Triplet <name>`. Run `.\build.ps1 -Help` for the full
list. (_PowerShell reserves `-Debug` as a common parameter, so the debug build
flag is `-DebugBuild`._)

To assemble a distributable folder (exe + DLLs + assets):

```powershell
.\scripts\package_windows.ps1 -BuildDir build-win\Release -OutDir dist\windows-x64 `
  -VcpkgRoot C:\dev\vcpkg -Triplet x64-windows
```

### Docker

```bash
docker build -t gameplayfootball-dev .
# or: docker compose up
```

The image configures and builds a Debug tree under `/workspace/build` and runs
the test suite. See [`Dockerfile`](Dockerfile) and
[`docker-compose.yml`](docker-compose.yml).

### NixOS

The repository ships a [`shell.nix`](shell.nix) providing every dependency
(SDL2 family, OpenGL/Mesa, OpenAL, SQLite, Boost, Xvfb, clang-tools, doxygen,
graphviz). Enter it and build with `--no-deps`:

```bash
nix-shell          # or: nix develop
./build.sh --no-deps
```

---

## Controls

> Default bindings. Keyboard keys and gamepad buttons can be remapped, and
> gamepads calibrated, under **Settings > Controllers**. Gamepad names below
> use the Xbox layout (PlayStation: A = Cross, B = Circle, X = Square,
> Y = Triangle).

### In-Game

Most action buttons do one thing with the ball and another without it.

| Action (with the ball / without it) | Keyboard | Gamepad |
|--------------------------------------|----------|---------|
| Move player | Arrow keys | Left stick |
| Short pass / Press the ball carrier | **S** | **A** |
| High pass or cross / Sliding tackle | **A** | **B** |
| Long through pass / Keeper rushes out | **W** | **Y** |
| Shoot / Team pressure | **D** | **X** |
| Switch player | **Q** | **LB** |
| Sprint (tap twice to knock the ball on) | **E** | **RB** |
| Slow, close-control dribble | **C** | **RT** |
| Pause | **Escape** | **Start** |
| Match statistics overlay | **Tab** | — |

Hold an action button to charge power; the gauge above the player shows it.

| Combination | Keyboard | Gamepad |
|-------------|----------|---------|
| One-two (pass, then run for the return) | **Q** + **S** | **LB** + **A** |
| Chip shot | **Q** + **D** | **LB** + **X** |
| Finesse (placed) shot | **C** + **D** | **RT** + **X** |
| Fake shot | **D**, then **S** before the kick | **X**, then **A** |
| Super Cancel (manual movement, no auto-touches) | **E** + **C** | **RB** + **RT** |

Menus use the arrow keys / left stick or D-pad, **Enter** / **A** to confirm
and **Escape** / **B** to go back. **F12** quits the game. Escape, Tab and F12
cannot be assigned to match actions.

**Gamepad options** (Settings > Controllers > Gamepads > your pad):

- **Layout**: PES (the table above) or FIFA, where **B** shoots, **X** is
  the high pass / cross, **RT** sprints and **RB** is slow dribble / finesse
  (RB + B is a finesse shot). Defending buttons are the same in both.
- **Invert vertical**, **Stick deadzone** (15–30%, raise it for a drifting
  stick) and **Rumble** (off / half / full). Only pads controlling a team
  rumble.
- Settings are saved per gamepad model, so a pad keeps them whichever USB port
  or connection order it uses.

**Keyboard bindings follow physical key positions**, so other layouts get the
same hand position: on AZERTY the default pass/shoot keys are **Z Q S D**,
switch is **A** and sprint is **E**.

**If a gamepad that is playing disconnects during a match**, the game pauses
with **Controller Select** highlighted. Reconnect the pad and assign it to
your team there; resuming without doing so hands that team to the CPU.

### Gameplay Options

- Match duration is selectable in five-minute steps from 5 to 90 minutes. It
  measures active play time, so the clock stopping while the ball is out does
  not shorten the selected match.
- Human slow-dribble, run, and sprint speeds can be tuned independently under
  **Settings > Gameplay**. The factory values preserve the original movement.
- Player switching can be **Assisted** or **Fully manual**. In fully manual
  mode, control changes only when **Switch player** is pressed, even after an
  AI teammate wins or receives the ball. Press **Short pass** while controlling
  an off-ball teammate to call for a pass from the AI ball carrier.
- The pre-match **Game Plan > Tactics** menu includes **Counter attack** and
  **Zone pressure** controls, plus **Support distance** for shorter combinations
  or wider passing options. They influence forward outlets, support-run
  frequency, spacing, and selective secondary pressure without forcing every
  team into the same high-tempo style.

### Menu Navigation

| Action | Key |
|--------|-----|
| Navigate | Arrow keys |
| Confirm | **Enter** |
| Back | **Escape** |

---

## Configuration & Assets

- **Save data** is stored via SQLite (matches, leagues, careers).
- **Language** can be changed in the Settings menu (English, Spanish, French,
  German, Portuguese).
- **Your settings persist across rebuilds.** Graphics options (resolution,
  fullscreen), gamepad mapping/calibration and keyboard bindings are saved to
  `football.config` next to the binary. The build seeds that file from the
  factory template only when it is missing, so relinking the game never wipes
  your configuration. On macOS the game keeps its settings in
  `~/Library/Application Support/Gameplay Football`, which builds never touch.
  To start over, pass `--reset-config` to `build.sh` (Linux/macOS) or
  `-ResetConfig` to `build.ps1` (Windows); direct CMake users can run
  `cmake --build <dir> --target reset-config` (once per configuration under the
  Visual Studio generator). A reset copies the factory template over the build
  tree's config — it needs no rebuild, and on macOS it leaves `Application
  Support` alone. `--clean` / `-Clean` remove the whole build directory and run
  before the reset, so `--clean --reset-config` still leaves a factory config.
- Assets live in [`data/`](data/) — SQLite databases, media, and locale files.
  They are copied next to the binary automatically at build time via CMake
  `POST_BUILD`; `scripts/setup_assets.sh` handles manual/symlink installs.

---

## Testing

The project includes five Google Test suites that run headless (no display, no
game window needed), so logic can be verified in CI and on any machine:

| Suite | Target | What it validates |
|-------|--------|-------------------|
| Math | `gameplayfootball_math_tests` | Vector3, Matrix3, Quaternion, bluntmath |
| Ball physics | `gameplayfootball_velocity_tests` | Player sprint/fatigue state machine |
| Match integration | `gameplayfootball_integration_tests` | Full 90-second headless match |
| League integration | `gameplayfootball_league_integration_tests` | League flow & persistence |
| Career | `gameplayfootball_career_tests` | Career mode logic |

Run them yourself:

```bash
cmake -S . -B build-test \
  -DGAMEPLAYFOOTBALL_BUILD_GAME=OFF \
  -DBUILD_TESTING=ON
cmake --build build-test --parallel
ctest --test-dir build-test --output-on-failure
```

Headless mode (`-DGAMEPLAYFOOTBALL_BUILD_GAME=OFF`) compiles only the modules
the tests need, so no SDL/OpenGL/OpenAL headers or display server are required.

---

## Project Structure

```
League-Soccer/
├── src/                   # C++17 source
│   ├── base/              # Math (Vector3, Matrix3, Quaternion), logging, utilities
│   ├── framework/         # Engine core: scheduler, task sequences, worker threads
│   ├── managers/          # High-level managers (scene, system, resource, task, event)
│   ├── scene/             # Scene graph — 2D/3D objects, resources
│   ├── systems/           # Rendering (OpenGL), audio (OpenAL), physics subsystems
│   ├── onthepitch/        # Match simulation, player AI, ball physics, referee
│   ├── menu/              # All UI screens + the GUI2 widget framework
│   ├── data/              # Game data structures (match, player, team, history)
│   ├── league/            # League code, SQLite queries, game defines
│   ├── hid/               # Keyboard + gamepad input abstractions
│   ├── loaders/           # Asset loaders (ASE models, images, audio)
│   ├── types/             # Base patterns (Observer, Singleton, RefCounted, …)
│   ├── utils/             # Shared utilities (localization, database, GUI)
│   └── misc/              # Standalone helpers
├── tests/                 # Google Test unit & integration suites
├── data/                  # Runtime assets (SQLite DB, media, locale)
├── scripts/               # Linux/Windows setup + packaging helpers
├── build.sh / run.sh      # One-shot Linux helpers
├── build.ps1 / run.ps1    # One-shot Windows helpers
├── shell.nix              # NixOS dev-shell
├── Dockerfile             # Containerized dev environment
├── vcpkg.json             # Windows dependency manifest
├── CMakeLists.txt         # Build configuration
├── sources.cmake          # Source-file list
└── ARCHITECTURE.md        # Deep-dive design doc
```

See **[ARCHITECTURE.md](ARCHITECTURE.md)** for a detailed design overview
(threading model, layer diagram, module descriptions, patterns).

---

## Development

Quick debug build with IDE/clangd support:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel
```

Code style is enforced by [`.clang-format`](.clang-format) (Google / C++17).
Format before committing — CI fails on any file that doesn't match:

```bash
clang-format -i src/my_file.cpp                       # single file
find src -name '*.cpp' -o -name '*.hpp' | xargs clang-format -i   # all C++
```

`clang-tidy` runs on changed files in CI to catch additional issues.

**CMake options:**

| Option | Default | Effect |
|--------|---------|--------|
| `GAMEPLAYFOOTBALL_BUILD_GAME` | `ON` | Build the full SDL/OpenGL game binary |
| `BUILD_TESTING` | `OFF` | Build and register the Google Test suites |
| `GAMEPLAYFOOTBALL_BUILD_DOCS` | `OFF` | Add a `docs` CMake target that runs Doxygen |

---

## Roadmap & Contributing

Every roadmap phase is tracked in **[ROADMAP.md](ROADMAP.md)** — modernization,
testing infrastructure, gameplay, platform & UX, developer experience, and the
advanced career modes are all marked done, with new ideas welcome.
Known defects and missing features in match play and Career mode are listed by
priority in **[docs/gap-list.md](docs/gap-list.md)**; it is the best place to
pick up work.

> **Note on GitHub Issues:** the Issues tab on GitHub is **not active** for
> this project, so bug reports and feature requests cannot be filed there.
> Contribution is pull-request based:
>
> - Found a bug or want a feature? **Send a pull request** — it is the most
>   reliable way to get something addressed. See
>   **[CONTRIBUTING.md](CONTRIBUTING.md)** for guidelines.
> - Fork the repo, create a feature branch from `master`, and open a PR against
>   `master`.

PRs are always welcome — pick any roadmap item or fix you'd like to tackle, then
send a pull request.

---

## Acknowledgements

- **[Bastiaan Konings Schuiling](http://www.properlydecent.com/)** — original
  author of GameplayFootball.
- **[Google Brain / Google Research Football](https://github.com/google-research/football)** —
  library modernization and CMake improvements.
- **All community contributors** who have submitted fixes, features, and
  improvements.

---

## License

This project is licensed under the **[Apache License 2.0](LICENSE)**.

*Original GameplayFootball code by Bastiaan Konings Schuiling; build on the
Google Research Football modernization and the contributions of the open-source
community.*
