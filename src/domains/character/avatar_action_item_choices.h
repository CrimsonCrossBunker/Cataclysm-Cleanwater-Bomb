#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_AVATAR_ACTION_ITEM_CHOICES_H
#define CATA_SRC_DOMAINS_CHARACTER_AVATAR_ACTION_ITEM_CHOICES_H

class Character;
class item_location;
class map;
namespace ccb::sim
{
class WorldRuntime;
}

namespace ccb::domains::character
{
bool action_has_pending_choice( const ccb::sim::WorldRuntime *rt ) noexcept;
item_location select_throw_item_choice( Character &you, map &here );
}

#endif
