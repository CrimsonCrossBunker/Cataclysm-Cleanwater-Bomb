#include "session/multiplayer/mp_mod_compat.h"

#include <map>
#include <utility>

#include "domains/systems/cata_path.h"
#include "domains/systems/color.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "session/multiplayer/mp_protocol.h"

namespace cata_mp
{

namespace
{

struct coop_entry {
    mod_coop status;
    const char *note;
};

// Generic note for any enabled mod we don't ship and haven't vetted.  These are
// dropped into the user's mods/ folder; we can't reason about their sync safety,
// and a mod mismatch between host and client is a common cause of client crashes.
const char *third_party_note = translate_marker(
                                   "CO-OP: untested third-party mod.  This mod is not bundled with the game and has not been vetted for co-op; it may desync or crash the joining player.  Both players must have the exact same mods installed." );

// True when a mod is NOT shipped with the game.  Bundled (and core) mods load
// from the data dir; downloaded/third-party mods load from the user mods/ dir.
// Unknown or unresolvable ids are treated as third-party (warn, not silently ok).
bool is_third_party_mod( const std::string &ident, const mod_manager *const mman )
{
    if( mman == nullptr ) {
        return true;
    }
    const MOD_INFORMATION *const info = mman->find_mod( mod_id( ident ) );
    if( info == nullptr ) {
        return true;
    }
    if( info->core ) {
        return false;
    }
    return info->path.get_logical_root() == cata_path::root_path::user;
}

void add_incompatible_mods( std::map<std::string, coop_entry> &table )
{
    table.emplace( "skyisland", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Moves between the island and the mainland as separate dimensions; co-op shares one world and cannot place the two players in different dimensions." )
    } );
    table.emplace( "Isolation_Protocol", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Every elevator descent teleports you into a freshly generated instanced level; co-op's single shared map can't hold two players on different levels." )
    } );
    table.emplace( "magiclysm", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Leans heavily on teleport spells and scripted (effect-on-condition) effects that don't apply to the remote player, and long-range teleports break the shared map." )
    } );
    table.emplace( "mindovermatter", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Psionic powers are scripted and run only on your own client; teleportation powers break the shared map and self-heals desync from the host." )
    } );
    table.emplace( "mom_knacks_only", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Built on Mind Over Matter, which is not co-op compatible." )
    } );
    table.emplace( "xedra_evolved", coop_entry {
        mod_coop::incompatible,
        translate_marker( "CO-OP: NOT COMPATIBLE.  Paraclesian, vampire and dream powers are scripted and run only on your own client, and several mechanics teleport you to separate maps (dream realm, pocket dungeons)." )
    } );
}

void add_warn_mods( std::map<std::string, coop_entry> &table )
{
    table.emplace( "xedra_evolved_innawoods", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Inherits Xedra Evolved's scripted powers, which don't apply to the remote player." )
    } );
    table.emplace( "bombastic_perks", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Perk leveling is driven by kill events that aren't credited to the remote player, so the joining player gains no perks." )
    } );
    table.emplace( "perk_melee_system", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Perk bonuses are applied by scripting that doesn't reach the remote player, so the joining player's bonuses won't apply in shared combat." )
    } );
    table.emplace( "package_bionic_professions", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Bionics aren't synced, so a joining player's passive bonuses and active bionic powers won't apply on the host." )
    } );
    table.emplace( "extra_mut_scens", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  The mutagen-gland system runs only on your own client and won't sync to the remote player." )
    } );
    table.emplace( "sorcerer", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Spell effects run only on your own client; only direct damage reaches the shared world." )
    } );
    table.emplace( "crazy_cataclysm", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Some scripted effects (e.g. the immortal snail instant-kill) don't apply to the remote player." )
    } );
    table.emplace( "deadly_bites", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Infection applies correctly, but its status and death-warning UI may not show for the remote player." )
    } );
    table.emplace( "Tamable_Wildlife", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  Pet ownership and control across two players is unresolved; the joining player's tamed pets may be uncontrollable." )
    } );
    // personal_portal_storms: intentionally omitted (treated as ok).
    table.emplace( "hunvre", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: may break.  The scripted intro and the sleep-death mechanic run only on the host and are skipped for the remote player." )
    } );
    table.emplace( "MMA", coop_entry {
        mod_coop::warn,
        translate_marker( "CO-OP: minor issues.  Most works, but on-kill style buffs aren't credited to the remote player." )
    } );
}

// Keyed by mod_id::str().  See the 2026-06 audit for the per-mod reasoning.
const std::map<std::string, coop_entry> &coop_table()
{
    static const std::map<std::string, coop_entry> table = []() {
        std::map<std::string, coop_entry> result;
        add_incompatible_mods( result );
        add_warn_mods( result );
        return result;
    }
    ();
    return table;
}

} // namespace

mod_coop mod_coop_status( const std::string &ident, const mod_manager *const mman )
{
    // Explicit per-mod classification from the audit always wins.
    const auto it = coop_table().find( ident );
    if( it != coop_table().end() ) {
        return it->second.status;
    }
    // Anything else: bundled mods are fine; unvetted third-party mods warn.
    return is_third_party_mod( ident, mman ) ? mod_coop::warn : mod_coop::ok;
}

std::string mod_coop_note( const std::string &ident, const mod_manager *const mman )
{
    const auto it = coop_table().find( ident );
    if( it != coop_table().end() ) {
        return _( it->second.note );
    }
    return is_third_party_mod( ident, mman ) ? _( third_party_note ) : std::string();
}

std::vector<std::string> ordered_mod_tokens( const mod_manager &mman,
        const std::vector<mod_id> &active_mods )
{
    std::vector<std::string> tokens;
    tokens.reserve( active_mods.size() );
    for( const mod_id &id : active_mods ) {
        const MOD_INFORMATION *const info = mman.find_mod( id );
        if( info != nullptr && !info->version.empty() ) {
            tokens.push_back( id.str() + "@" + info->version );
        } else {
            tokens.push_back( id.str() );
        }
    }
    return tokens;
}

std::string compute_content_hash( const mod_manager &mman,
                                  const std::vector<mod_id> &active_mods )
{
    return compute_content_hash( ordered_mod_tokens( mman, active_mods ) );
}

} // namespace cata_mp
