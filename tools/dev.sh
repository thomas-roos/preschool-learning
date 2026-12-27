#!/bin/sh
# Builds and runs the program on this PC, in a container: only podman is needed.
#   tools/dev.sh          build and start it in a window, with sound
#   tools/dev.sh check    any target of the Makefile
# With the SDL2 development files on the PC, "make run" does the same without a container.
set -e
cd "$(dirname "$0")/.."
image=localhost/preschool-build
podman build -q -t "$image" tools > /dev/null
mkdir -p .home  # the bones of the test runs

set -- "${@:-run}"
run=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
wayland=$run/${WAYLAND_DISPLAY:-wayland-0}
args=
[ ! -S "$wayland" ] || args="$args -v $wayland:/run/display/wayland-0 -e WAYLAND_DISPLAY=wayland-0"
[ ! -S "$run/pulse/native" ] || args="$args -v $run/pulse/native:/run/display/pulse -e PULSE_SERVER=unix:/run/display/pulse"
[ ! -d /tmp/.X11-unix ] || args="$args -v /tmp/.X11-unix:/tmp/.X11-unix:ro -e DISPLAY"
# shellcheck disable=SC2086 # several arguments
exec podman run --rm --init --userns=keep-id --security-opt label=disable --network none $args \
    -e XDG_RUNTIME_DIR=/run/display -e SDL_RENDER_DRIVER=software -e SDL_FRAMEBUFFER_ACCELERATION=0 -e HOME=/w/.home \
    -v "$PWD:/w" -w /w "$image" make "$@"
