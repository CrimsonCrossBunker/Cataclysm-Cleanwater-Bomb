
#include <cata_lazy.h>
#include <crafting_enums.h>
#include <global_vars.h>
#include <item_components.h>
#include <item_contents.h>
#include <item_location.h>
#include <item_pocket.h>
#include <item_uid.h>
#include <math_parser_diag_value.h>
#include <safe_reference.h>
#include <type_id.h>
#include <visitable.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "bionics.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "craft_command.h"
#include "creature.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enum_bitset.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h"
#include "game_constants.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "mill.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_tname.h"
#include "item_transformation.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"


static const material_id material_wool( "wool" );
static const trait_id trait_WOOLALLERGY( "WOOLALLERGY" );

void item::set_var( const std::string &key, diag_value value )
{
    item_vars[ key ] = std::move( value );
    has_item_vars_ = true;
}

double item::get_var( std::string_view key, double default_value ) const
{
    if( !has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->dbl();
    }

    return default_value;
}

std::string item::get_var( std::string_view key, std::string default_value ) const
{
    if( !has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->str();
    }

    return default_value;
}

tripoint_abs_ms item::get_var( std::string_view key, tripoint_abs_ms default_value ) const
{
    if( !has_item_vars_ ) {
        return default_value;
    }
    if( diag_value const *ret = maybe_get_value( key ); ret ) {
        return ret->tripoint();
    }

    return default_value;
}

void item::remove_var( const std::string &key )
{
    item_vars.erase( key );
    has_item_vars_ = !item_vars.empty();
}

// item_vars is keyed by std::string, but the public accessors take a
// std::string_view. Reuse a thread_local buffer for the lookup key so we avoid
// a heap allocation on every get_value/maybe_get_value/has_var call. The
// returned reference is only valid until the next call on the same thread,
// which is fine: each caller consumes it immediately for a single map lookup.
static const std::string &sv_to_var_key( std::string_view name )
{
    thread_local std::string key_buf;
    key_buf.assign( name.data(), name.size() );
    return key_buf;
}

diag_value const &item::get_value( std::string_view name ) const
{
    if( !has_item_vars_ ) {
        return global_variables::null_diag_value;
    }
    return global_variables::_common_get_value( sv_to_var_key( name ), item_vars );
}

diag_value const *item::maybe_get_value( std::string_view name ) const
{
    if( !has_item_vars_ ) {
        return nullptr;
    }
    return global_variables::_common_maybe_get_value( sv_to_var_key( name ), item_vars );
}

bool item::has_var( std::string_view name ) const
{
    return has_item_vars_ && item_vars.count( sv_to_var_key( name ) ) > 0;
}

void item::erase_var( const std::string &name )
{
    item_vars.erase( name );
    has_item_vars_ = !item_vars.empty();
}

void item::clear_vars()
{
    item_vars.clear();
    has_item_vars_ = false;
}

bool item::is_owned_by( const Character &c, bool available_to_take ) const
{
    // owner.is_null() implies faction_id( "no_faction" ) which shouldn't happen, or no owner at all.
    // either way, certain situations this means the thing is available to take.
    // in other scenarios we actually really want to check for id == id, even for no_faction
    if( get_owner().is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "Character %s has no faction", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == get_owner();
}

bool item::is_owned_by( const monster &m, bool available_to_take ) const
{
    // owner.is_null() implies faction_id( "no_faction" ) which shouldn't happen, or no owner at all.
    // either way, certain situations this means the thing is available to take.
    // in other scenarios we actually really want to check for id == id, even for no_faction
    if( get_owner().is_null() ) {
        return available_to_take;
    }
    for( const std::pair<const faction_id, faction> &fact : g->faction_manager_ptr->all() ) {
        if( fact.second.mon_faction != m.faction.id() ) {
            continue;
        }
        return fact.first == get_owner();
    }
    return false;
}

bool item::is_old_owner( const Character &c, bool available_to_take ) const
{
    if( get_old_owner().is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "Character %s has no faction.", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == get_old_owner();
}

std::string item::get_old_owner_name() const
{
    if( !g->faction_manager_ptr->get( get_old_owner() ) ) {
        debugmsg( "item::get_owner_name() item %s has no valid nor null faction id", tname() );
        return "no owner";
    }
    return g->faction_manager_ptr->get( get_old_owner() )->get_name();
}

std::string item::get_owner_name() const
{
    if( !g->faction_manager_ptr->get( get_owner() ) ) {
        debugmsg( "item::get_owner_name() item %s has no valid nor null faction id ", tname() );
        return "no owner";
    }
    return g->faction_manager_ptr->get( get_owner() )->get_name();
}

void item::set_owner( const faction_id &new_owner )
{
    owner = new_owner;
    for( item *e : contents.all_items_top() ) {
        e->set_owner( new_owner );
    }
}

void item::set_owner( const Character &c )
{
    if( !c.get_faction() ) {
        debugmsg( "item::set_owner() Character %s has no valid faction", c.disp_name() );
        return;
    }
    set_owner( c.get_faction()->id );
}

faction_id item::get_owner() const
{
    validate_ownership();
    return owner;
}

faction_id item::get_old_owner() const
{
    validate_ownership();
    return old_owner;
}

void item::validate_ownership() const
{
    if( !old_owner.is_null() && !g->faction_manager_ptr->get( old_owner, false ) ) {
        remove_old_owner();
    }
    if( !owner.is_null() && !g->faction_manager_ptr->get( owner, false ) ) {
        remove_owner();
    }
}

const std::string &item::symbol() const
{
    if( has_itype_variant() && _itype_variant->alt_sym ) {
        return *_itype_variant->alt_sym;
    }
    return type->sym;
}

nc_color item::get_fault_color( const nc_color base_color ) const
{
    fault_severity severity = fault_severity::none;
    for( const fault_id &fault : faults ) {
        severity = std::max( severity, fault->severity() );
        if( severity == fault_severity::critical ) {
            break;
        }
    }

    switch( severity ) {
        case fault_severity::none:
            return base_color;
        case fault_severity::minor:
            return c_light_red;
        case fault_severity::major:
            return red_background( c_black );
        case fault_severity::critical:
            return yellow_background( c_yellow );
        default:
            return base_color;
    }
}

nc_color item::color_in_inventory( const Character *const ch ) const
{
    const Character &player_character = ch ? *ch : get_player_character();

    // Only item not otherwise colored gets colored as favorite
    nc_color ret = is_favorite ? c_white : c_light_gray;
    if( type->can_use( "learn_spell" ) ) {
        const use_function *iuse = get_use( "learn_spell" );
        const learn_spell_actor *actor_ptr =
            static_cast<const learn_spell_actor *>( iuse->get_actor_ptr() );
        for( const std::string &spell_id_str : actor_ptr->spells ) {
            const spell_id sp_id( spell_id_str );
            std::optional<int> max_book_level = sp_id->get_max_book_level();
            if( player_character.progression().magic->knows_spell( sp_id ) &&
                !player_character.progression().magic->get_spell( sp_id ).is_max_level( player_character ) &&
                !( max_book_level.has_value() &&
                   player_character.progression().magic->get_spell( sp_id ).get_level() >= max_book_level.value() ) ) {
                ret = c_yellow;
            }
            if( !player_character.progression().magic->knows_spell( sp_id ) &&
                player_character.progression().magic->can_learn_spell( player_character, sp_id ) ) {
                return c_light_blue;
            }
        }
    } else if( has_flag( flag_WET ) ) {
        ret = c_cyan;
    } else if( has_flag( flag_LITCIG ) ) { // NOLINT(bugprone-branch-clone)
        ret = c_red;
    } else if( is_armor() && player_character.has_trait( trait_WOOLALLERGY ) &&
               ( made_of( material_wool ) || has_own_flag( flag_wooled ) ) ) {
        ret = c_red;
    } else if( is_filthy() || has_own_flag( flag_DIRTY ) ) {
        ret = c_brown;
    } else if( ( is_relic() && !has_flag( flag_MUNDANE ) ) || has_flag( flag_RELIC_PINK ) ) {
        ret = c_pink;
    } else if( is_bionic() ) {
        if( ccb::domains::character::is_installable( player_character,  this, false ).success() &&
            ( !player_character.has_bionic( type->bionic->id ) || type->bionic->id->dupes_allowed ) ) {
            ret = ccb::domains::character::bionic_installation_issues( player_character,  type->bionic->id ).empty() ? c_green : c_red;
        } else if( !has_flag( flag_NO_STERILE ) ) {
            ret = c_dark_gray;
        }
    } else if( has_flag( flag_LEAK_DAM ) && has_flag( flag_RADIOACTIVE ) && damage() > 0 ) {
        ret = c_light_green;
    } else if( ( active && !has_temperature() ) || ( is_corpse() && can_revive() ) ) {
        // Active items show up as yellow (corpses only if reviving)
        ret = c_yellow;
    } else if( is_medication() || is_medical_tool() ) {
        ret = c_light_blue;
    } else if( is_food() ) {
        // Give color priority to allergy (allergy > inedible by freeze or other conditions)
        // TODO: refactor u.will_eat to let this section handle coloring priority without duplicating code.
        if( ccb::domains::character::allergy_type( player_character,  *this ) != morale_type::NULL_ID() ) {
            return c_red;
        }

        // Default: permafood, drugs
        // Brown: rotten (for non-saprophages) or non-rotten (for saprophages)
        // Dark gray: inedible
        // Red: morale penalty
        // Yellow: will rot soon
        // Cyan: edible
        // Light Cyan: will rot eventually
        const ret_val<edible_rating> rating = ccb::domains::character::will_eat( player_character,  *this );
        // TODO: More colors
        switch( rating.value() ) {
            case EDIBLE:
            case TOO_FULL:
                ret = c_cyan;

                // Show old items as yellow
                if( is_going_bad() ) {
                    ret = c_yellow;
                }
                // Show perishables as a separate color
                else if( goes_bad() ) {
                    ret = c_light_cyan;
                }

                break;
            case INEDIBLE:
            case INEDIBLE_MUTATION:
                ret = c_dark_gray;
                break;
            case ALLERGY:
            case ALLERGY_WEAK:
            case CANNIBALISM:
            case PARASITES:
                ret = c_red;
                break;
            case ROTTEN:
                ret = c_brown;
                break;
            case NAUSEA:
                ret = c_pink;
                break;
            case NO_TOOL:
                break;
        }
    } else if( is_gun() ) {
        // Guns are green if you are carrying ammo for them
        // ltred if you have ammo but no mags
        // Gun with integrated mag counts as both
        for( const ammotype &at : ammo_types() ) {
            // get_ammo finds uncontained ammo, find_ammo finds ammo in magazines.
            // Pass now=false: we want "does the player possess compatible ammo/mags?",
            // not "can this be reloaded right this second?".
            bool has_ammo = !ccb::domains::character::get_ammo( player_character,  at ).empty() ||
                            !ccb::domains::character::find_ammo( player_character,  *this, false, -1, false ).empty();
            bool has_mag = magazine_integral() ||
                           !ccb::domains::character::find_ammo( player_character,  *this, true, -1, false ).empty();
            if( has_ammo && has_mag ) {
                ret = c_green;
                break;
            } else if( has_ammo || has_mag ) {
                ret = c_light_red;
                break;
            }
        }
    } else if( is_ammo() ) {
        // Likewise, ammo is green if you have guns that use it
        // ltred if you have the gun but no mags
        // Gun with integrated mag counts as both
        bool has_gun = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [this]( const item & i ) {
            return i.ammo_types().count( ammo_type() );
        } );
        bool has_mag = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [this]( const item & i ) {
            return i.magazine_integral() && i.ammo_types().count( ammo_type() );
        } );
        has_mag = has_mag ? true :
                  player_character.cache_has_item_with( "is_magazine", &item::is_magazine,
        [this]( const item & i ) {
            return i.ammo_types().count( ammo_type() );
        } );

        if( has_gun && has_mag ) {
            ret = c_green;
        } else if( has_gun || has_mag ) {
            ret = c_light_red;
        }
    } else if( is_magazine() ) {
        // Magazines are green if you have guns and ammo for them
        // ltred if you have one but not the other
        bool has_gun = player_character.cache_has_item_with( "is_gun", &item::is_gun,
        [this]( const item & it ) {
            return it.magazine_compatible().count( typeId() ) > 0;
        } );
        // Pass now=false so a full magazine still counts as "you have ammo for it"
        // when the player is still carrying spare loose rounds of the same type.
        bool has_ammo = !ccb::domains::character::find_ammo( player_character,  *this, false, -1, false ).empty();
        if( has_gun && has_ammo ) {
            ret = c_green;
        } else if( has_gun || has_ammo ) {
            ret = c_light_red;
        }
    } else if( is_book() ) {
        const islot_book &tmp = *type->book;
        if( player_character.has_identified( typeId() ) ) {
            if( tmp.skill && // Book can improve skill: blue
                player_character.get_skill_level_object( tmp.skill ).can_train() &&
                player_character.get_knowledge_level( tmp.skill ) >= tmp.req &&
                player_character.get_knowledge_level( tmp.skill ) < tmp.level
              ) { //NOLINT(bugprone-branch-clone)
                ret = c_light_blue;
            } else if( type->can_use( "MA_MANUAL" ) &&
                       !player_character.progression().martial_arts_data->has_martialart( martial_art_learned_from( *type ) ) ) {
                ret = c_light_blue;
            } else if( tmp.skill && // Book can't improve skill right now, but maybe later: pink
                       player_character.get_skill_level_object( tmp.skill ).can_train() &&
                       player_character.get_knowledge_level( tmp.skill ) < tmp.level ) {
                ret = c_pink;
            } else if( !ccb::domains::character::studied_all_recipes( player_character, 
                           *type ) ) { // Book can't improve skill anymore, but has more recipes: yellow
                ret = c_yellow;
            }
        } else if( ( tmp.skill || type->can_use( "MA_MANUAL" ) ) ||
                   !ccb::domains::character::studied_all_recipes( player_character,  *type ) ) {
            // Book can teach you something and hasn't been identified yet
            ret = c_red;
        } else {
            // "just for fun" book that they haven't read yet
            ret = c_light_red;
        }
    }
    return ret;
}

void item::handle_pickup_ownership( Character &c )
{
    const map &here = get_map();

    if( is_owned_by( c ) ) {
        return;
    }
    // Add ownership to item if unowned
    if( owner.is_null() ) {
        set_owner( c );
    } else {
        if( !is_owned_by( c ) && c.capabilities().requires_prompts ) {
            const std::vector<Creature *> candidates = g->get_creatures_if( [&c, &here]( const Creature & cr ) {
                return &cr != &c && rl_dist( cr.pos_abs(), c.pos_abs() ) < MAX_VIEW_DISTANCE &&
                       cr.sees( here, c );
            } );
            struct theft_witness {
                Creature *creature;
                const npc *witness_npc;
                int monster_difficulty;
            };
            std::vector<theft_witness> witnesses;
            for( Creature *cr : candidates ) {
                const npc *const witness_npc = cr->as_npc();
                const monster *const witness_mon = witness_npc ? nullptr : cr->as_monster();
                bool owned_by = false;
                if( witness_npc ) {
                    owned_by = is_owned_by( *witness_npc );
                } else if( witness_mon ) {
                    owned_by = is_owned_by( *witness_mon );
                }
                if( owned_by ) {
                    witnesses.push_back( {
                        cr, witness_npc, witness_mon ? witness_mon->type->get_total_difficulty() : 0
                    } );
                }
            }
            std::sort( witnesses.begin(), witnesses.end(),
            []( const theft_witness & lhs, const theft_witness & rhs ) {
                if( !lhs.witness_npc && !rhs.witness_npc ) {
                    // Sort more difficult monsters first
                    return lhs.monster_difficulty > rhs.monster_difficulty;
                } else if( lhs.witness_npc && !rhs.witness_npc ) {
                    return true;
                } else if( !lhs.witness_npc && rhs.witness_npc ) {
                    return false;
                }
                return npc::theft_witness_compare( lhs.witness_npc, rhs.witness_npc );
            } );
            for( const theft_witness &w : witnesses ) {
                if( !w.witness_npc ) {
                    // Sorted to have NPCs first
                    break;
                }
                w.witness_npc->say( "<witnessed_thievery>", 7 );
            }
            if( !witnesses.empty() ) {
                set_old_owner( get_owner() );
                witnesses[0].creature->witness_thievery( this );
            }
            set_owner( c );
        }
    }
}

void item::on_pickup( Character &p )
{
    // Fake characters are used to determine pickup weight and volume
    if( p.is_fake() ) {
        return;
    }
    // if game is loaded - don't want ownership assigned during char creation
    if( get_player_character().getID().is_valid() ) {
        handle_pickup_ownership( p );
    }
    contents.on_pickup( p, this );

    ccb::domains::character::flag_encumbrance( p );
    ccb::domains::character::on_item_acquire( p,  *this );
}

void item::update_inherited_flags()
{
    inherited_tags_cache.clear();

    auto const inehrit_flags = [this]( FlagsSetType const & Flags ) {
        for( flag_id const &f : Flags ) {
            if( f->inherit() ) {
                inherited_tags_cache.insert( f );
            }
        }
    };

    for( const item *e : is_gun() ? gunmods() : toolmods() ) {
        // gunmods fired separately do not contribute to base gun flags
        if( !e->is_gun() ) {
            inehrit_flags( e->get_flags() );
            inehrit_flags( e->type->get_flags() );
        }
    }

    for( const item_pocket *pocket : contents.get_container_pockets() ) {
        if( pocket->inherits_flags() ) {
            for( const item *e : pocket->all_items_top() ) {
                inehrit_flags( e->get_flags() );
                inehrit_flags( e->type->get_flags() );
            }
        }
    }

    // ensure efiles in device can be used in darkness if edevice can be used in darkness
    if( has_flag( flag_CAN_USE_IN_DARK ) ) {
        for( item *file : efiles() ) {
            file->set_flag( flag_CAN_USE_IN_DARK );
        }
    }

    hot_flags_inherited = 0;
    const FlagsSetType &inherited = inherited_tags_cache;
    for( const flag_id &f : inherited ) {
        hot_flags_inherited |= hot_bit_for( f );
    }

    update_prefix_suffix_flags();
}

void item::update_prefix_suffix_flags()
{
    prefix_tags_cache.clear();
    suffix_tags_cache.clear();
    auto const insert_prefix_suffix_flags = [this]( FlagsSetType const & Flags ) {
        for( flag_id const &f : Flags ) {
            update_prefix_suffix_flags( f );
        }
    };
    insert_prefix_suffix_flags( get_flags() );
    insert_prefix_suffix_flags( type->get_flags() );
    insert_prefix_suffix_flags( inherited_tags_cache );
}

void item::update_prefix_suffix_flags( const flag_id &f )
{
    if( !f->item_prefix().empty() ) {
        prefix_tags_cache.insert( f );
    }
    if( !f->item_suffix().empty() ) {
        suffix_tags_cache.insert( f );
    }
}
