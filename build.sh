#!/usr/bin/env bash
# build.sh – one-shot build for League-Soccer / Gameplay Football on Linux.
#
# Installs dependencies (if needed), configures CMake, and builds the game.
# Runtime assets (media/, databases/, locale/) are copied next to the binary
# automatically by the CMake POST_BUILD step. football.config is seeded from the
# factory template only when missing, so your saved settings survive rebuilds;
# pass --reset-config to start from the template again.
#
# Usage:
#   ./build.sh [options]
#
# Options:
#   --release       Optimised build (default)
#   --debug         Debug build with assertions
#   --clean         Remove build/ before building
#   --reset-config  Replace build/football.config with the factory template
#                   before building. On macOS this only affects the build tree;
#                   your settings in ~/Library/Application Support/ keep.
#   --no-deps       Skip the dependency-install step (use the system libraries)
#   --jobs N        Parallel compile jobs (default: memory-aware, ~3 GiB/job)
#   --test          Run the test suite after building
#   --package       Assemble release package into dist/ after building
#   --help, -h      Show this message
#
# Examples:
#   ./build.sh                        # release build, installs deps first
#   ./build.sh --debug --clean        # clean debug build
#   ./build.sh --no-deps              # rebuild using already-installed deps
#   ./build.sh --test                 # build and run ctest

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_TYPE=Release
CLEAN=false
RESET_CONFIG=false
INSTALL_DEPS=true
RUN_TESTS=false
PACKAGE=false
JOBS=""

usage() {
  sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
  exit 0
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --release)  BUILD_TYPE=Release; shift ;;
    --debug)    BUILD_TYPE=Debug; shift ;;
    --clean)    CLEAN=true; shift ;;
    --reset-config) RESET_CONFIG=true; shift ;;
    --no-deps)  INSTALL_DEPS=false; shift ;;
    --jobs)     JOBS="$2"; shift 2 ;;
    --test)     RUN_TESTS=true; shift ;;
    --package)  PACKAGE=true; shift ;;
    --help|-h)  usage ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
done

# Pick a safe default number of parallel compile jobs when --jobs was not
# given. Each compiler process can use ~1-3 GB of RAM on the Boost-heavy
# translation units in this project, so naively using `nproc` can exhaust
# memory and hang the machine on low-RAM laptops. Allow ~3 GB per job based on
# the system's total physical RAM, and never exceed the CPU count.
#   8 GB  -> 2 jobs   16 GB -> 5 jobs   64 GB -> 21 jobs
default_jobs() {
  local cpus=4 mem_kb=0 jobs
  if command -v nproc >/dev/null 2>&1; then
    cpus="$(nproc)"
  elif command -v sysctl >/dev/null 2>&1; then
    cpus="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"   # macOS has no nproc
  fi
  if [[ -r /proc/meminfo ]]; then
    mem_kb="$(awk '/^MemTotal:/ {print $2}' /proc/meminfo 2>/dev/null || echo 0)"
  elif command -v sysctl >/dev/null 2>&1; then
    mem_kb="$(( $(sysctl -n hw.memsize 2>/dev/null || echo 0) / 1024 ))"
  fi
  local mem_mb=$(( mem_kb / 1024 ))   # convert KiB -> MiB
  if (( mem_mb >= 3072 )); then
    jobs="$(( mem_mb / 3072 ))"       # ~3 GiB per job
  else
    jobs=1
  fi
  (( jobs > cpus )) && jobs="$cpus"
  (( jobs < 1 )) && jobs=1
  echo "$jobs"
}

if [[ -z "${JOBS}" ]]; then
  JOBS="$(default_jobs)"
  echo "==> No --jobs given; using ${JOBS} parallel job(s) (memory-aware)."
fi

cd "${SCRIPT_DIR}"

OS_NAME="$(uname -s)"

# ── 1. Dependencies ──────────────────────────────────────────────────────────
if [[ "${INSTALL_DEPS}" == true ]]; then
  echo "==> Installing build dependencies…"
  if [[ "${OS_NAME}" == "Darwin" ]]; then
    bash scripts/setup_macos_deps.sh
  else
    bash scripts/setup_linux_deps.sh
  fi
fi

# ── 2. Clean ─────────────────────────────────────────────────────────────────
# Clean runs before the reset below: --clean wipes build/, so seeding the
# factory config beforehand would be thrown away.
if [[ "${CLEAN}" == true ]]; then
  echo "==> Removing build/ …"
  rm -rf build/
fi

# ── 3. Reset runtime configuration (optional) ────────────────────────────────
# Copy the factory template over the build tree's football.config. The copy
# happens here rather than relying on a relink, so reset works even when the
# executable is up to date and the CMake POST_BUILD step never runs. Without
# --reset-config the POST_BUILD step preserves whatever config is already there,
# including your in-game settings.
# macOS: this only touches the build tree. Your real settings live in
# ~/Library/Application Support/Gameplay Football and are never removed here;
# the packaged app copies them back in on launch.
if [[ "${RESET_CONFIG}" == true ]]; then
  echo "==> Resetting build/football.config to the factory template…"
  mkdir -p build/data
  cp -f data/football.config build/football.config
  cp -f data/football.config build/data/football.config
fi

# ── 4. Configure ─────────────────────────────────────────────────────────────
echo "==> Configuring (${BUILD_TYPE})…"

EXTRA_CMAKE_ARGS=()
if command -v ninja >/dev/null 2>&1; then
  EXTRA_CMAKE_ARGS+=("-G" "Ninja")
fi

if [[ "${OS_NAME}" == "Darwin" ]]; then
  if command -v brew >/dev/null 2>&1; then
    EXTRA_CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=$(brew --prefix)")
  elif [[ -d /opt/homebrew ]]; then
    EXTRA_CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=/opt/homebrew")
  elif [[ -d /usr/local ]]; then
    EXTRA_CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=/usr/local")
  fi
fi

# "${array[@]+...}" keeps an empty array from tripping `set -u` in the
# bash 3.2 that macOS ships.
cmake -S . -B build -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" ${EXTRA_CMAKE_ARGS[@]+"${EXTRA_CMAKE_ARGS[@]}"}

# Symlink compile_commands.json for IDEs
if [[ -f build/compile_commands.json ]]; then
  ln -sf build/compile_commands.json compile_commands.json
fi

# ── 5. Build ─────────────────────────────────────────────────────────────────
echo "==> Building with ${JOBS} parallel job(s)…"
cmake --build build --parallel "${JOBS}"

# ── 6. Tests (Optional) ──────────────────────────────────────────────────────
if [[ "${RUN_TESTS}" == true ]]; then
  echo "==> Running test suite…"
  ctest --test-dir build --output-on-failure
fi

# ── 7. Package (Optional) ────────────────────────────────────────────────────
if [[ "${PACKAGE}" == true ]]; then
  if [[ "${OS_NAME}" == "Darwin" ]]; then
    echo "==> Packaging the app into dist/macos…"
    bash scripts/package_macos.sh --build-dir build --out-dir dist/macos --strip --zip
  else
    echo "==> Packaging release into dist/linux-x64…"
    bash scripts/package_linux.sh --build-dir build --out-dir dist/linux-x64 --strip
  fi
fi

echo
echo "Build complete. Run the game with:  ./run.sh"
echo "(or:  cd build && ./gameplayfootball)"
