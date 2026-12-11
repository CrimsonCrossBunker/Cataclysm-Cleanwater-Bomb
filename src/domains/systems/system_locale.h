#pragma once
#ifndef CATA_SRC_SYSTEM_LANGUAGE_H
#define CATA_SRC_SYSTEM_LANGUAGE_H

#include <optional>
#include <string>

class options_manager;

// Functions to query system locale settings
namespace SystemLocale
{

// Detect system language, returns a supported game language code (eg. "fr"),
// or std::nullopt if detection failed or system language is not supported by the game
std::optional<std::string> Language( const options_manager *opts = nullptr );

// Detect whether current system locale uses metric system
// Returns std::nullopt if detection fails
std::optional<bool> UseMetricSystem();

// Apply the global C++ locale matching the selected USE_LANG option value.
void apply_global_locale( const std::string &lang );

} // namespace SystemLocale

#endif // CATA_SRC_SYSTEM_LANGUAGE_H
