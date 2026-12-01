# The Vacuum

A Windows screen saver, rendered with Vulkan: a whirlpool made of stars, drawing everything in
its swirl down into a vortex. It is built on [The Milky Way](https://github.com/dmongrel/The-Milky-Way)'s
renderer and sky.

| | |
|---|---|
| ![From above](docs/captures/view-60.png) | ![Looking into the vortex](docs/captures/view-225.png) |
| ![Low over the swirl](docs/captures/view-883.png) | ![A medium view](docs/captures/view-728.png) |

## What it shows

About 786,000 particles in a deep electric blue, with brighter near-white blue stars and now and
then a purplish strand or a glowing lilac ball among them, swirl in three arms around a vortex,
over a haze of darker blue. Blobs of dark dust, drawn out along the flow, hide parts of the
swirl. The arms are narrow where they pour into the vortex and widen outward until, near the
edge, they all but fill the gaps between them. Out on the disc the arms, dim and close to the
blue between them, break into lighter blobs of the same shape. They brighten only as they pour
into the throat, where their light thins into streaks. The brightest part is the lip of the
vortex and the way down it.

The energy is at the vortex, where the matter is torn apart. Away from it the swirl calms: it
dims, the violet and lilac fade back into blue, and the blobs, dust and glows even out, until
near the edge it is quiet and nearly uniform.

Every particle lives the same life, offset in time:

1. It is born at the outer end of an arm, where the swirl begins.
2. It spirals inward, turning faster and falling faster as it goes: about twice The Milky Way's
   rotation at mid-radius, a turn every 6.6 s at the lip of the vortex, several turns a second
   in the throat.
3. It drops over the lip and down the throat, fading into black. There its life ends, and it is
   born again at the edge, about 80 seconds after it was born the last time.

No arm is drawn as a shape. Every particle follows the same path, and the ones born at one point
lie along a logarithmic spiral, so the arms are made by the flow itself. A share of the
particles are born in knots that stream down the arms together.

Under the particles, the whirlpool's surface glows with gas that moves with the swirl and crowds
into a bright ring at the lip. The surface is opaque around the vortex, so the throat shows only
from above, down its mouth, where the walls descend into blackness.

The camera always stays above the whirlpool, between 14° and 45° over its plane, so it never
looks straight down. It orbits against the swirl, so the swirl never seems to run backwards. It
drifts between close passes over the swirl, medium views that the whirlpool still fills from edge
to edge, and slanting views down into the vortex, and banks slowly from side to side, up to 15°
either way. No two minutes look the same.

Every so often, about one every 17 seconds, an asteroid falls in from behind the camera: a chipped,
lumpy rock, mostly small, now and then a big one, tumbling as it goes. The vortex lights it a
bright blue-white; its far side takes the indigo of the swirl below. Most fall onto an arm; about
a third arc down into the throat. As it falls it shrinks, so the whirlpool it falls toward seems
far off and immense. Near the surface it glows like a meteor, the face it travels toward hottest,
orange to yellow, with sparks streaming off behind. Just before it hits it turns to blocks and
breaks into glowing pieces, which stream on to the surface and join the swirl, cooling to its
blue: on an arm they shear away along it and fade in, and in the throat they whip round and go
down into the dark.

![A big asteroid falling in, lit by the vortex](docs/captures/asteroid-9.png)

### How it works

The flow has a closed form: r^1.5 falls linearly with age, and a particle orbits at
ω = C / r^1.5, so the angle it has turned is a logarithm of its radius
([`src/sim/whirlpool.h`](src/sim/whirlpool.h)). The GPU places every particle from that formula
and the time, every frame ([`shaders/stars.vert`](shaders/stars.vert)). The CPU only builds the
particle list once, at start-up.

The surface is z = −depth · (1/r² − 1/rOut²): flat outside, dished toward the hub, then the
throat. For each pixel, [`shaders/volume.frag`](shaders/volume.frag) finds where the view ray
first dips below the surface and shades the swirl's gas or the throat's walls there. Particles near
the vortex test the same surface between themselves and the camera, so the walls of the throat
hide each other and the opaque ring hides the throat from low angles.

The asteroids are scheduled from the time alone, like everything else: time is cut into 16 s
slots, and a hash of each slot's number gives its flights ([`src/sim/asteroids.h`](src/sim/asteroids.h)).
Each rock is traced on a camera-facing quad as a signed-distance shape, then, as it breaks up,
as voxels on a grid that grows coarser ([`shaders/rock.frag`](shaders/rock.frag)). Its sparks and
debris are points ([`shaders/debris.vert`](shaders/debris.vert)); the debris takes the whirlpool's
own flow from where it lands. A bloom from the scene's mip
chain and an ACES curve finish the frame.

## Installing

Right-click `build\the-vacuum.scr` and choose **Install**, or copy it to `C:\Windows\System32`
and pick **The Vacuum** in Screen Saver Settings.

## Building

MSYS2 UCRT64 (`gcc`, `g++`, `windres`, `glslc` from `mingw-w64-ucrt-x86_64-shaderc`) on `PATH`,
plus CMake and Ninja (CLion's bundled copies work):

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/whirlpool_test.exe
```

This builds `build/the-vacuum.scr`. The test checks that the camera never goes below the
whirlpool, that every particle's life runs from the outer edge to the bottom of the throat, that
the swirl turns about twice as fast as The Milky Way, and that the asteroids come at the right
rate, start behind the camera, keep clear of it, and land on an arm or in the throat, in view.

No Vulkan SDK is needed: [volk](third_party/volk) loads `vulkan-1.dll` at run time. The shaders are
compiled with `glslc -Werror` and embedded in the `.scr`.

## Running

| Argument | Behaviour |
|----------|-----------|
| (none) or `/s` | Full screen on every monitor; any key, click or mouse movement ends it |
| `/w` | A 1600×900 window, for development; Esc closes it |
| `/p <hwnd>` | Live preview in the Screen Saver Settings dialog |
| `/c` | There is nothing to configure: a short message box |

### Development switches

All are environment variables. With none set, the saver behaves as a plain screen saver.

| Variable | Effect |
|----------|--------|
| `VACUUM_LOG` | `1`: trace to `%TEMP%\the-vacuum.log`; anything else is the path. Includes fps every 5 s and GPU time per pass every 300 frames |
| `VACUUM_CAPTURE` | In `/w`: write the frame at `VACUUM_CAPTURE_AT` s (default 5) to this png/jpg/bmp and exit |
| `VACUUM_TIME` | Start the clock this many seconds in |
| `VACUUM_OFFSCREEN` | Draw into an offscreen image instead of the window, unthrottled |
| `VACUUM_VOLUME_SCALE` | Draw the surface at 1/N resolution (1–4; default 1) |
| `VACUUM_VALIDATION` | Khronos validation layer, if the loader can find it |

`tools/capture.sh <prefix> <t> ...` writes captures to `docs/captures`, and `tools/bench.sh`
prints the GPU time per pass.

## Layout

```
src/main.cpp, src/app/      arguments, windows per monitor, input gate, the loop, log
src/sim/whirlpool.*         the model: shape, flow, particle generation
src/sim/camera.*            the orbit above the whirlpool
src/sim/asteroids.*         when the asteroids fall, their paths, heat and breakup
src/render/                 Vulkan: context, renderer (surface, sky, particles, bloom, tonemap)
shaders/common.glsl         the frame's uniforms, the surface, the arms, flowing noise
shaders/volume.frag         the surface: the swirl's gas and the throat
shaders/stars.vert          every particle's place in its life
shaders/sky.frag            stars and Hubble deep-field galaxies
shaders/rock.*              an asteroid's shape and light, traced whole, then as voxels
shaders/debris.vert         an asteroid's glow, sparks and debris
tests/whirlpool_test.cpp    the camera, a particle's life, the speed, the asteroids
```

## License

MIT. See [LICENSE](LICENSE). Third-party work: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
