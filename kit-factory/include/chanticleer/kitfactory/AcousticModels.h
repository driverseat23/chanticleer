#pragma once

// Drums and cymbals modelled on how the real instruments vibrate, and the gated
// hall they play in. Ported from prototypes/kit_a3_grey_cathedral.py (and the
// cymbal from kit_c3_crooked_swing.py), drawing the same random numbers in the
// same order, so each render is the sound that was approved by ear.

#include "chanticleer/kitfactory/Dsp.h"
#include "chanticleer/kitfactory/Recipe.h"

#include <string>

namespace chanticleer::kitfactory
{

bool isAcousticModel (const std::string& model);
bool isAcousticStage (const std::string& stage);

// Renders one round robin: model, then the recipe's chain, then the -1 dBFS finish.
Signal renderAcoustic (const Recipe& recipe, int roundRobin);

} // namespace chanticleer::kitfactory
