#pragma once
// Preset storage for Liberty EQ: factory presets in code, user presets as small text files.
// Standard library only (std::filesystem), no platform dialogs.
#include <string>
#include <utility>
#include <vector>

#include "eq_params.h"

namespace liberty { namespace eq {

struct Preset
{
    std::string name;
    std::string category;                       // Dubstep, EDM, Metal, Custom
    std::vector<std::pair<int, double>> values; // parameter id -> plain value. Missing ones take their defaults.
    bool factory = false;
};

const std::vector<Preset>& factoryPresets();
const std::vector<std::string>& presetCategories();

std::string userPresetFolder();                          // created on demand
std::vector<Preset> loadUserPresets();
bool saveUserPreset (const Preset& p, bool overwrite, std::string* error); // false + "exists" if it exists and !overwrite
bool deleteUserPreset (const Preset& p);
bool userPresetExists (const std::string& category, const std::string& name);

}} // namespace liberty::eq
