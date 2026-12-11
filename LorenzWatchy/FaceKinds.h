#pragma once
#include <stdint.h>

enum WatchFace : uint8_t {
    LORENZ_FACE, SKELETON_FACE, WALK_FACE, BURN_FACE, CELESTIAL_FACE,
    ADAPTIVE_FACE, ORBITAL_FACE, TREE_FACE, HORIZONS_FACE, SAND_FACE,
    HOURS_FACE, WATCH_FACE_COUNT
};

inline bool validWatchFace(uint8_t face) { return face<WATCH_FACE_COUNT; }
inline const char *watchFaceName(uint8_t face) {
    static const char *const names[]={"Lorenz","Monochrome Skeleton","Random Walk","Quiet Burn",
        "Celestial / Lunar","Complex Adaptive","Orbital","Tree of Today","Three Horizons","Sand Glass","Remaining Hours"};
    return names[validWatchFace(face)?face:0];
}
