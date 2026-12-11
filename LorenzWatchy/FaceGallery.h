#pragma once
#include <Adafruit_GFX.h>
#include "Model.h"
#include "FaceKinds.h"

class FaceGallery {
public:
    static void render(Adafruit_GFX &g,uint8_t face,const SavedData &data,uint32_t now,const DisplayOptions &options);
    static bool selfTest();
};
