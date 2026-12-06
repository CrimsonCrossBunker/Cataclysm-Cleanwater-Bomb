#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_SPELLBOOK_CALLBACK_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_SPELLBOOK_CALLBACK_H

#include <vector>

#include "domains/systems/magic.h"
#include "legacy_frontends/menus/uilist.h"

class spellbook_callback : public uilist_callback
{
    private:
        std::vector<spell_type> spells;
    public:
        void add_spell( const spell_id &sp );
        void refresh( uilist *menu ) override;
        float desired_extra_space_right( ) override;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_SPELLBOOK_CALLBACK_H
