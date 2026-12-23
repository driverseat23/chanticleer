#pragma once

#include "chanticleer/kitfactory/Dsp.h"
#include "chanticleer/kitfactory/Recipe.h"

#include <string>

namespace chanticleer::kitfactory
{

// True if this renderer knows the recipe's model and every stage it plays through.
bool isSupported (const Recipe& recipe);

// Renders one round robin (0-based) of a recipe: mono, 48 kHz, peak at -1 dBFS.
// Round robin k uses seed + 1000 k (format v1). Throws std::invalid_argument for
// an unknown model or a missing parameter.
Signal renderRecipe (const Recipe& recipe, int roundRobin);

// Measurements used to compare renderers (test T3), computed like the Python
// reference's metrics().
struct Metrics
{
    double peakDbfs = 0.0;
    int decayToMinus40DbMs = 0;
    double levelAtEndDb = 0.0;
    double spectralCentroidHz = 0.0;
    int lengthMs = 0;
};

Metrics measure (const Signal& x);

} // namespace chanticleer::kitfactory
