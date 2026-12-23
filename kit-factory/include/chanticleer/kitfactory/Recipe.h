#pragma once

// A sound recipe and a kit, as described in docs/recipe-format.md (format v1).
// Parsing from JSON happens in the command-line tool; this is the plain data.

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace chanticleer::kitfactory
{

struct Drift
{
    double tunePct = 0.0;
    double decayPct = 0.0;
    double pulsePct = 0.0;
};

// One step of a recipe's chain, applied after the model: a room, a saturation, ...
struct Stage
{
    std::string name;
    std::map<std::string, double> numbers;

    double number (const std::string& key) const;
};

struct Recipe
{
    std::string id;
    std::string pad;
    std::string model;
    std::uint64_t seed = 0;
    std::map<std::string, double> numbers;              // params that are single numbers
    std::map<std::string, std::vector<double>> lists;   // params that are lists of numbers
    std::vector<Stage> chain;
    int roundRobins = 1;
    std::optional<Drift> drift;

    double number (const std::string& name) const;
    const std::vector<double>& list (const std::string& name) const;
};

struct KitPad
{
    std::string pad;
    std::string recipeFile;
    double levelDb = 0.0;
    std::optional<std::string> chokeGroup;
};

struct Kit
{
    std::string id;
    std::string bank;
    std::string name;
    std::vector<KitPad> pads;
};

} // namespace chanticleer::kitfactory
