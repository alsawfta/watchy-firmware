# Watch faces

Open Settings with Menu, select the first **Face** row, and press Menu. Up and
Down choose among the 11 faces. Menu saves the choice; Back cancels. Back leaves
Settings. The choice survives restarting the watch. Up and Down on the watch
face still cycle through the existing six information views.

All ten added faces update once per second. The Lorenz face retains its existing
flow, clock-seconds, and star settings. The existing screen-clean setting also
applies to the new faces; selecting a different face performs one clean refresh.

| Face | Functional behavior |
| --- | --- |
| Lorenz | Existing numerical Lorenz attractor and clock. |
| Monochrome Skeleton | Actual hour, minute, and second hands. Five spur gears share a module; centers, opposing rotation, tooth-count speed ratios, and mesh phase are constrained mathematically. The driving wheel turns once per minute. |
| Random Walk | Daily seeded eight-direction random walk with reflecting edges and a 640-point rolling trail. The path advances three steps each second and reconstructs from the date after a restart. |
| Quiet Burn | Candle height follows the remaining waking day; its flame changes every second. |
| Celestial / Lunar | Local Gregorian date/time, tabular civil Hijri date, calculated Moon illumination/phase, approximate lunar age, and local sunrise/sunset. The civil calendar can differ from observed religious dates. |
| Complex Adaptive | 32 agents interact through local separation, alignment, and cohesion, with bounded random steering on a wrapping field. |
| Orbital | Schematic Sun/Earth/Moon positions from solar and lunar longitude, local sunrise/sunset, Moon illumination, and a separately labeled seconds marker. Orbital positions follow astronomical time. |
| Tree of Today | A daily seeded branching tree sways; its retained leaf fraction follows the remaining waking day. |
| Three Horizons | Remaining waking day, current clock hour, and Monday-based local week, with seconds on the clock and hour countdown. |
| Sand Glass | Sand quantities follow the remaining waking day using triangular chamber areas. Falling grains update every second. |
| Remaining Hours | Remaining waking hours and a seconds countdown to the configured day end. |

The waking day starts at 07:00 and ends at 23:00 by default. Change **Day starts**
and **Day ends** in Settings. Overnight schedules are supported. Clock and day
boundaries use the saved location's timezone and daylight-saving rules.

Solar geometry uses [SunCalc 1.9.0](https://github.com/mourner/suncalc/tree/v1.9.0)
under its included BSD license. The adaptive face follows the local interaction
model described by [Craig Reynolds](https://www.red3d.com/cwr/boids/).

On a new watch the clock uses UTC until you choose a city. The weather and
prayer views show the setup prompt, and local sunrise and sunset appear after
city selection. See the [setup instructions](../README.md#choose-your-city).
