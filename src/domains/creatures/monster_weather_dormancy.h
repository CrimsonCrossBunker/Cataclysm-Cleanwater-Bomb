#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_MONSTER_WEATHER_DORMANCY_H
#define CATA_SRC_DOMAINS_CREATURES_MONSTER_WEATHER_DORMANCY_H

#include "core/monster_fwd.h"

class map;

namespace ccb::domains::creatures
{
struct weather_dormancy_access;

void initialize_weather_exposure( monster &mon );
bool is_weather_frozen( const monster &mon );
bool is_weather_dormant( const monster &mon );
bool is_deep_frozen( const monster &mon );
double frozen_temperature_c( const monster &mon );
void warm_frozen_body( monster &mon, int adjusted_damage );
void init_frozen_temperature( monster &mon, double celsius );
void refresh_weather_exposure_if_initialized( monster &mon );
void inherit_weather_exposure( monster &mon, const monster &source );
bool seek_weather_shelter_in_move( monster &mon, map &here, bool can_seek_idle,
                                   bool &moved_below );
void disturb_hibernation( monster &mon );
void update_weather_exposure( monster &mon, bool force = false );
} // namespace ccb::domains::creatures

#endif // CATA_SRC_DOMAINS_CREATURES_MONSTER_WEATHER_DORMANCY_H
