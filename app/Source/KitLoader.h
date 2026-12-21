#pragma once

#include "chanticleer/DrumKit.h"

#include <memory>

// Builds the factory kit from the WAVs packed into the app while building.
// Message thread only (it allocates and decodes). Returns nullptr if the kit
// is missing or damaged, so the app still opens, silent.
std::unique_ptr<chanticleer::DrumKit> loadFactoryKit();
