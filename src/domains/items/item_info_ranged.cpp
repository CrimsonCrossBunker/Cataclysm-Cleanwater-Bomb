#include "item_sub_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/options.h"
using namespace ccb::internal::item_sub_split;

static std::string format_compatible_mag_names( const std::set<itype_id> &mag_compatible,
        const ccb::sim::WorldRuntime *world )
{
    if( !options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                            "SHOW_GUN_VARIANTS" ) ) {
        const std::vector<itype_id> compat_sorted = sorted_lex( mag_compatible );
        return enumerate_as_string( compat_sorted, []( const itype_id & id ) {
            return item::nname( id );
        } );
    }
    std::set<std::string> compat;
    for( const itype_id &i : mag_compatible ) {
        const std::set<std::string> all_variant_names = i->all_variant_names();
        if( all_variant_names.empty() ) {
            compat.insert( item::nname( i ) );
            continue;
        }
        compat.insert( all_variant_names.begin(), all_variant_names.end() );
    }
    return enumerate_as_string( compat );
}

std::string ccb::domains::items::print_compatible_mags_or_flags( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    std::string display = _( "<bold>Compatible magazines</bold>:" );

    // check magazines
    std::set<itype_id> mag_compatible = ccb::domains::items::magazine_compatible( item_self );
    if( !mag_compatible.empty() ) {
        display += _( "\n<bold>Types</bold>: " ) + format_compatible_mag_names( mag_compatible, world );
    }

    // check flags
    const std::set<flag_id> flag_restrictions = item_self.get_contents().magazine_flag_restrictions();
    if( !flag_restrictions.empty() ) {
        const std::string flag_names = enumerate_as_string( flag_restrictions,
        []( const flag_id & e ) {
            return e->name();
        } );
        display += _( "\n<bold>Form factors</bold>: " ) + flag_names;
    }

    return display;
}


namespace
{

bool resolve_gun_info_ammo( const item &item_self, const item *mod, std::vector<iteminfo> &info,
                            const iteminfo_query *parts, item &tmp, const item *&loaded_mod,
                            const itype *&curammo )
{
    if( !ccb::domains::items::ammo_required( *( mod ) ) ||
        ccb::domains::items::has_ammo_data( *( mod ) ) ) {
        curammo = ccb::domains::items::ammo_data( *( loaded_mod ) );
        return !( ccb::domains::items::ammo_required( *( mod ) ) && curammo == nullptr );
    }
    tmp = *mod;
    if( tmp.ammo_types().size() == 1 && *tmp.ammo_types().begin() == ammotype::NULL_ID() ) {
        itype_id default_bore_type_id = itype_id::NULL_ID();
        for( const itype_id &bore_type_id : item_self.type->gun->default_mods ) {
            std::map<ammotype, std::set<itype_id>> magazine_adaptor = item::find_type(
                                                    bore_type_id )->mod->magazine_adaptor;
            if( !magazine_adaptor.empty() && !magazine_adaptor.begin()->second.empty() ) {
                default_bore_type_id = bore_type_id;
                item tmp_mod( bore_type_id );
                tmp.put_in( tmp_mod, pocket_type::MOD );
                item tmp_mag( *magazine_adaptor.begin()->second.begin() );
                tmp_mag.ammo_set( magazine_adaptor.begin()->first->default_ammotype() );
                tmp.put_in( tmp_mag, pocket_type::MAGAZINE_WELL );
                break;
            }
        }
        if( parts->test( iteminfo_parts::GUN_DEFAULT_BORE ) ) {
            insert_separation_line( info );
            if( default_bore_type_id != itype_id::NULL_ID() ) {
                info.emplace_back( "GUN",
                                   _( "Weapon is <bad>missing a bore mod</bad>, stats below assume the default bore mod: " ),
                                   string_format( "<stat>%s</stat>", default_bore_type_id->nname( 1 ) ) );
            } else {
                info.emplace_back( "GUN", _( "Weapon is <bad>missing a bore mod</bad>. " ) );
                return false;
            }
        }
    }
    itype_id default_ammo = ccb::domains::items::magazine_current( *( mod ) ) ?
                            ccb::domains::items::common_ammo_default( tmp ) : tmp.ammo_default();
    if( !default_ammo.is_null() ) {
        tmp.ammo_set( default_ammo );
    } else if( !ccb::domains::items::magazine_default( tmp ).is_null() ) {
        for( item *i : tmp.get_contents().all_items_top() ) {
            if( i->is_magazine() ) {
                tmp.remove_item( *i );
                tmp.on_contents_changed();
            }
        }
        item tmp_mag( ccb::domains::items::magazine_default( tmp ) );
        tmp_mag.ammo_set( tmp_mag.ammo_default() );
        tmp.put_in( tmp_mag, pocket_type::MAGAZINE_WELL );
    }
    loaded_mod = &tmp;
    curammo = ccb::domains::items::ammo_data( *( loaded_mod ) );
    if( loaded_mod == nullptr || loaded_mod->typeId().str() == "none" || curammo == nullptr ) {
        if( ccb::domains::items::magazine_current( item_self ) ) {
            const itype_id mag_default = ccb::domains::items::magazine_current( item_self )->ammo_default();
            if( mag_default.is_null() ) {
                debugmsg( "gun %s has magazine %s with no default ammo",
                          item_self.typeId().c_str(),
                          ccb::domains::items::magazine_current( item_self )->typeId().c_str() );
                return false;
            }
            curammo = &mag_default.obj();
        } else {
            debugmsg( "loaded a nun or ammo_data() is nullptr" );
            return false;
        }
    }
    if( parts->test( iteminfo_parts::GUN_DEFAULT_AMMO ) ) {
        insert_separation_line( info );
        info.emplace_back( "GUN",
                           _( "Weapon is <bad>not loaded</bad>, so stats below assume the default ammo: " ),
                           string_format( "<stat>%s</stat>", curammo->nname( 1 ) ) );
    }
    return true;
}

void append_gun_damage_and_range_info( const item *mod, const item *loaded_mod,
                                       const islot_gun &gun, const itype *curammo,
                                       Character &player_character, std::vector<iteminfo> &info,
                                       const iteminfo_query *parts )
{
    if( parts->test( iteminfo_parts::GUN_DAMAGE ) ) {
        insert_separation_line( info );
    }
    if( ccb::domains::items::ammo_required( *( mod ) ) ) {
        const int gun_damage = ccb::domains::items::gun_damage( *( loaded_mod ), true,
                               false ).total_damage();
        const bool pellets = curammo->ammo->count > 1;
        const int pellet_count = curammo->ammo->count;
        const int pellet_damage = ccb::domains::items::gun_damage( *( loaded_mod ), true,
                                  true ).total_damage();

        if( parts->test( iteminfo_parts::GUN_DAMAGE_PELLETS ) && pellets ) {
            info.emplace_back( "GUN", colorize( _( "Point blank damage" ), c_bold ) + ": ", "<num>",
                               iteminfo::no_flags, gun_damage );
            info.emplace_back( "GUN", "damage_per_pellet", _( "<num> per pellet" ),
                               iteminfo::no_newline | iteminfo::no_name, pellet_damage );
            info.emplace_back( "GUN", ", ", iteminfo::no_newline );
            info.emplace_back( "GUN", "amount_of_pellets", _( "<num> pellets" ),
                               iteminfo::no_newline | iteminfo::no_name, pellet_count );
            info.emplace_back( "GUN", " = ", iteminfo::no_newline );
        } else if( parts->test( iteminfo_parts::GUN_DAMAGE ) ) {
            info.emplace_back( "GUN", colorize( _( "Ranged damage" ), c_bold ) + ": ", iteminfo::no_newline );
        }
        if( parts->test( iteminfo_parts::GUN_DAMAGE_TOTAL ) ) {
            info.emplace_back( "GUN", "final_damage", "<num>",
                               iteminfo::no_newline | iteminfo::no_name,
                               pellets ? ( pellet_damage * pellet_count ) : gun_damage );
        }
    } else {
        info.emplace_back( "GUN", _( "Ranged damage" ), ": <num>", iteminfo::no_newline,
                           ccb::domains::items::gun_damage( *( mod ), false ).total_damage() );
    }
    info.back().bNewLine = true;

    if( ccb::domains::items::barrel_length( *( mod ) ).value() > 0 &&
        parts->test( iteminfo_parts::GUN_BARRELLENGTH ) ) {
        info.emplace_back( "GUN", string_format( _( "Barrel Length: <info>%d %s</info>" ),
                           convert_length( ccb::domains::items::barrel_length( *( mod ) ) ),
                           length_units( ccb::domains::items::barrel_length( *( mod ) ) ) ),
                           iteminfo::no_flags );
    }
    if( ccb::domains::items::ammo_required( *( mod ) ) &&
        curammo->ammo->critical_multiplier != 1.0 &&
        parts->test( iteminfo_parts::AMMO_DAMAGE_CRIT_MULTIPLIER ) ) {
        info.emplace_back( "GUN", _( "Critical multiplier: " ), "<num>",
                           iteminfo::no_flags, curammo->ammo->critical_multiplier );
    }
    int max_gun_range = ccb::domains::items::gun_range( *( loaded_mod ), &player_character );
    if( max_gun_range > 0 && parts->test( iteminfo_parts::GUN_MAX_RANGE ) ) {
        info.emplace_back( "GUN", _( "Maximum range: " ), "<num>", iteminfo::no_flags, max_gun_range );
    }
    int ammo_pierce = 0;
    if( ccb::domains::items::ammo_required( *( mod ) ) ) {
        ammo_pierce = get_ranged_pierce( *curammo->ammo );
    }
    if( parts->test( iteminfo_parts::GUN_ARMORPIERCE ) ) {
        info.emplace_back( "GUN", _( "Armor-pierce: " ), "",
                           iteminfo::no_newline, get_ranged_pierce( gun ) + ammo_pierce );
    }
    info.back().bNewLine = true;
}

void append_gun_handling_info( const item *mod, const item *loaded_mod, const item &tmp,
                               const Skill &skill, Character &player_character,
                               std::vector<iteminfo> &info, const iteminfo_query *parts,
                               const ccb::sim::WorldRuntime *world )
{
    double gun_dispersion = ccb::domains::items::gun_dispersion( *( mod ), world, false,
                            false ) / 100.0;
    if( ccb::domains::items::ammo_required( *( mod ) ) ) {
        gun_dispersion = ccb::domains::items::gun_dispersion( *( loaded_mod ), world, true, false ) / 100.0;
    }
    if( parts->test( iteminfo_parts::GUN_DISPERSION ) ) {
        info.emplace_back( "GUN", _( "Dispersion: " ), _( "<num> MOA" ),
                           iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::no_newline,
                           gun_dispersion );
    }
    info.back().bNewLine = true;

    std::pair<int, int> disp = ccb::domains::items::sight_dispersion( *( mod ), player_character );
    const int eff_disp = disp.second;
    const int point_shooting_limit = ccb::domains::character::point_shooting_limit( player_character,
                                     *mod );
    if( parts->test( iteminfo_parts::GUN_DISPERSION_SIGHT ) ) {
        if( point_shooting_limit <= eff_disp ) {
            info.emplace_back( "GUN", _( "Sight dispersion (point shooting): " ), _( "<num> MOA" ),
                               iteminfo::is_decimal | iteminfo::no_newline | iteminfo::lower_is_better,
                               point_shooting_limit / 100.0 );
        } else {
            info.emplace_back( "GUN", _( "Sight dispersion: " ), _( "<num> MOA" ),
                               iteminfo::is_decimal | iteminfo::no_newline | iteminfo::lower_is_better,
                               eff_disp / 100.0 );
        }
    }

    const bool bipod = mod->has_flag( flag_BIPOD );
    info.back().bNewLine = true;
    if( ccb::domains::items::gun_recoil( *( loaded_mod ), player_character ) ) {
        if( parts->test( iteminfo_parts::GUN_RECOIL ) ) {
            info.emplace_back( "GUN", _( "Effective recoil: " ), "<num> MOA",
                               iteminfo::is_decimal | iteminfo::no_newline | iteminfo::lower_is_better,
                               ccb::domains::items::gun_recoil( *( loaded_mod ), player_character ) / 100.0 );
        }
        if( bipod && parts->test( iteminfo_parts::GUN_RECOIL_BIPOD ) ) {
            info.emplace_back( "GUN", "bipod_recoil", _( " (with bipod <num> MOA)" ),
                               iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::no_name,
                               ccb::domains::items::gun_recoil( *( loaded_mod ), player_character, true ) / 100.0 );
        }
        if( parts->test( iteminfo_parts::GUN_RECOIL_THEORETICAL_MINIMUM ) ) {
            info.back().bNewLine = true;
            info.emplace_back( "GUN", _( "Theoretical minimum recoil: " ), "<num> MOA",
                               iteminfo::is_decimal | iteminfo::no_newline | iteminfo::lower_is_better,
                               ccb::domains::items::gun_recoil( *( loaded_mod ), player_character, true, true ) / 100.0 );
        }
        if( parts->test( iteminfo_parts::GUN_IDEAL_STRENGTH ) ) {
            info.emplace_back( "GUN", "ideal_strength", _( " (when strength reaches: <num>)" ),
                               iteminfo::lower_is_better | iteminfo::no_name,
                               ccb::domains::items::gun_base_weight( *( loaded_mod ) ) / 333.0_gram );
        }
    }
    info.back().bNewLine = true;

    if( parts->test( iteminfo_parts::GUN_RELOAD_TIME ) ) {
        info.emplace_back( "GUN", _( "Reload time: " ), _( "<num> moves" ),
                           iteminfo::lower_is_better, ccb::domains::items::get_reload_time( *( mod ) ) );
    }
    if( parts->test( iteminfo_parts::GUN_CURRENT_LOUDNESS ) ) {
        const bool is_default_fire_mode = ccb::domains::items::gun_current_mode( *
                                          ( loaded_mod ) ).tname() == "DEFAULT";
        const item::sound_data data = ( ccb::domains::items::ammo_required( *( mod ) ) &&
                                        !ccb::domains::items::has_ammo_data( *( mod ) ) ) ?
                                      ccb::domains::items::gun_noise( tmp, is_default_fire_mode ) :
                                      ccb::domains::items::gun_noise( *( loaded_mod ), is_default_fire_mode );
        info.emplace_back( "GUN", _( "Loudness with current fire mode: " ), "", iteminfo::lower_is_better,
                           data.volume );
    }
    if( parts->test( iteminfo_parts::GUN_USEDSKILL ) ) {
        info.emplace_back( "GUN", _( "Skill used: " ), "<info>" + skill.name() + "</info>" );
    }
}

std::string gun_capacity_label( const item *mod, const ammotype &at, bool annotate_wells )
{
    if( !annotate_wells ) {
        return _( "Capacity: " );
    }
    const item_pocket *p = ccb::domains::items::pocket_for_ammo( *mod, at );
    const pocket_data *pd = p != nullptr ? p->get_pocket_data() : nullptr;
    if( pd == nullptr ) {
        return _( "Capacity: " );
    }
    const std::string display = pd->pocket_name.translated();
    if( !display.empty() ) {
        return string_format( _( "Capacity (%s): " ), display );
    }
    if( !pd->pocket_id.empty() ) {
        return string_format( _( "Capacity (%s): " ), pd->pocket_id );
    }
    return _( "Capacity: " );
}

void append_gun_hammer_info( const item *mod, std::vector<iteminfo> &info,
                             const ccb::sim::WorldRuntime *const world )
{
    static const flag_id json_flag_SINGLE_ACTION( "SINGLE_ACTION" );
    static const flag_id json_flag_DA_SA( "DA_SA" );
    static const flag_id json_flag_DAO( "DAO" );
    const bool is_sa = mod->has_flag( json_flag_SINGLE_ACTION );
    const bool is_da_sa = mod->has_flag( json_flag_DA_SA );
    const bool is_dao = mod->has_flag( json_flag_DAO );
    if( !is_sa && !is_da_sa && !is_dao ) {
        return;
    }
    info.emplace_back( "GUN", _( "Trigger: " ), is_dao ? _( "double-action only (DAO)" ) :
                       is_da_sa ? _( "double-action / single-action (DA/SA)" ) :
                       _( "single-action (manual hammer)" ) );
    if( is_sa || is_da_sa ) {
        const bool cocked = ccb::domains::items::is_hammer_cocked( *mod );
        const bool need_cock = !cocked && ccb::domains::items::requires_manual_hammer_cock( *mod );
        info.emplace_back( "GUN", _( "Hammer: " ), cocked ? _( "<good>cocked</good>" ) :
                           need_cock ? _( "<bad>uncocked (needs cocking)</bad>" ) :
                           _( "<info>uncocked (double-action pull)</info>" ) );
        info.emplace_back( "GUN", _( "Hammer cock time: " ), _( "<num> moves" ),
                           iteminfo::lower_is_better, ccb::domains::items::hammer_cock_moves( world->u(), *mod ) );
    }
    if( is_da_sa || is_dao ) {
        info.emplace_back( "GUN", _( "Double-action dispersion: " ), _( "+<num>" ),
                           iteminfo::lower_is_better, ccb::domains::items::da_dispersion_penalty( *mod, &world->u() ) );
    }
}

void append_gun_chamber_info( const item *mod, std::vector<iteminfo> &info,
                              const ccb::sim::WorldRuntime *const world )
{
    if( ccb::domains::items::is_open_bolt( *mod ) ) {
        info.emplace_back( "GUN", _( "Action: " ), _( "open bolt (no +1 chamber)" ) );
        return;
    }
    if( !ccb::domains::items::supports_chamber( *mod ) ) {
        return;
    }
    if( mod->type->gun->open_bolt_auto ) {
        info.emplace_back( "GUN", _( "Action: " ),
                           ccb::domains::items::has_bolt_hold_open( *mod )
                           ? _( "closed bolt semi / open bolt auto (+1 chamber, bolt hold-open)" )
                           : _( "closed bolt semi / open bolt auto (+1 chamber)" ) );
    } else if( ccb::domains::items::has_bolt_hold_open( *mod ) ) {
        info.emplace_back( "GUN", _( "Action: " ),
                           _( "closed bolt (+1 chamber, bolt hold-open)" ) );
    } else {
        info.emplace_back( "GUN", _( "Action: " ), _( "closed bolt (+1 chamber)" ) );
    }
    static const flag_id json_flag_PUMP_ACTION( "PUMP_ACTION" );
    static const flag_id json_flag_LEVER_ACTION( "LEVER_ACTION" );
    const bool is_pump = mod->has_flag( json_flag_PUMP_ACTION );
    const bool is_lever = mod->has_flag( json_flag_LEVER_ACTION );
    if( ccb::domains::items::has_spent_chamber_casing( *mod ) ) {
        info.emplace_back( "GUN", _( "Chamber: " ),
                           is_pump ? _( "<bad>spent casing (needs pumping)</bad>" ) :
                           is_lever ? _( "<bad>spent casing (lever needs cycling)</bad>" ) :
                           _( "<bad>spent casing (bolt needs cycling)</bad>" ) );
    } else if( ccb::domains::items::has_chamber_round( *mod ) ) {
        const itype_id ch = ccb::domains::items::chambered_ammo_id( *mod );
        info.emplace_back( "GUN", _( "Chamber: " ),
                           string_format( "<stat>%s</stat>", ch->nname( 1 ) ) );
    } else if( ccb::domains::items::is_bolt_locked_open( *mod ) ) {
        info.emplace_back( "GUN", _( "Chamber: " ),
                           _( "<info>empty (bolt locked open)</info>" ) );
    } else {
        info.emplace_back( "GUN", _( "Chamber: " ), _( "empty" ) );
    }
    if( ccb::domains::items::is_manual_bolt_action( *mod ) ) {
        info.emplace_back( "GUN",
                           is_pump ? _( "Pump cycle time: " ) :
                           is_lever ? _( "Lever cycle time: " ) :
                           _( "Bolt cycle time: " ),
                           _( "<num> moves" ),
                           iteminfo::lower_is_better,
                           ccb::domains::items::bolt_cycle_moves( world->u(), *mod ) );
    }
}

void append_gun_magazine_capacity_info( const item &item_self, const item *mod,
                                        std::vector<iteminfo> &info, const iteminfo_query *parts,
                                        const ccb::sim::WorldRuntime *const world )
{
    const std::vector<const item *> loaded_mags = ccb::domains::items::magazines_current( *mod );
    if( ccb::domains::items::magazine_integral( *mod ) || !loaded_mags.empty() ) {
        if( !loaded_mags.empty() && parts->test( iteminfo_parts::GUN_MAGAZINE ) ) {
            std::string mag_names;
            for( size_t i = 0; i < loaded_mags.size(); ++i ) {
                if( i > 0 ) {
                    mag_names += ", ";
                }
                mag_names += loaded_mags[i]->tname();
            }
            info.emplace_back( "GUN", n_gettext( "Magazine: ", "Magazines: ", loaded_mags.size() ),
                               string_format( "<stat>%s</stat>", mag_names ) );
        }
        if( !mod->ammo_types().empty() && parts->test( iteminfo_parts::GUN_CAPACITY ) ) {
            const bool annotate_wells = ccb::domains::items::uses_firing_requirements( *mod );
            for( const ammotype &at : mod->ammo_types() ) {
                const int cap = ccb::domains::items::ammo_capacity( *mod, at, false, world );
                const std::string fmt = string_format(
                                            n_gettext( "<num> round of %s", "<num> rounds of %s", cap ),
                                            at->name() );
                info.emplace_back( "GUN", gun_capacity_label( mod, at, annotate_wells ), fmt,
                                   iteminfo::no_flags, cap );
                std::string ammo_details = ccb::domains::items::print_ammo( item_self, at );
                if( !ammo_details.empty() && !ccb::domains::items::magazine_integral( item_self ) ) {
                    info.emplace_back( "GUN", _( "Variants: " ), ammo_details, iteminfo::no_flags );
                }
            }
        }
    } else if( parts->test( iteminfo_parts::GUN_TYPE ) && !mod->ammo_types().empty() ) {
        info.emplace_back( "GUN", _( "Type: " ), enumerate_as_string( mod->ammo_types(),
        []( const ammotype & at ) {
            return at->name();
        }, enumeration_conjunction::none ) );
    }
    if( mod->is_gun() && parts->test( iteminfo_parts::GUN_CAPACITY ) ) {
        append_gun_chamber_info( mod, info, world );
        append_gun_hammer_info( mod, info, world );
    }
}

std::string format_pocket_ammo_usage_line( const item_pocket &p )
{
    int amount = 0;
    const itype *adata = nullptr;
    if( p.is_type( pocket_type::MAGAZINE_WELL ) ) {
        if( const item *m = p.magazine_current() ) {
            amount = m->ammo_remaining();
            adata = ccb::domains::items::ammo_data( *m );
        }
    } else {
        for( const item *e : p.all_items_top() ) {
            if( e->has_flag( flag_CASING ) ) {
                continue;
            }
            amount += e->charges > 0 ? e->charges : 1;
            if( adata == nullptr && e->is_ammo() ) {
                adata = e->type;
            }
        }
    }
    if( adata == nullptr || amount == 0 ) {
        return std::string();
    }
    std::string entry = adata->nname( amount );
    const pocket_data *pd = p.get_pocket_data();
    if( pd != nullptr ) {
        const std::string display = pd->pocket_name.translated();
        if( !display.empty() ) {
            entry = string_format( "%s: %s", display, entry );
        } else if( !pd->pocket_id.empty() ) {
            entry = string_format( "%s: %s", pd->pocket_id, entry );
        }
    }
    return entry;
}

void append_gun_ammo_usage_info( const item *mod, std::vector<iteminfo> &info,
                                 const iteminfo_query *parts )
{
    if( parts->test( iteminfo_parts::AMMO_REMAINING ) ) {
        if( ccb::domains::items::uses_firing_requirements( *mod ) ) {
            std::vector<std::string> loaded_lines;
            for( const item_pocket *p : ccb::domains::items::get_pockets( *mod,
            []( const item_pocket & q ) {
            return q.is_type( pocket_type::MAGAZINE_WELL ) || q.is_type( pocket_type::MAGAZINE );
            } ) ) {
                std::string entry = format_pocket_ammo_usage_line( *p );
                if( !entry.empty() ) {
                    loaded_lines.emplace_back( std::move( entry ) );
                }
            }
            if( !loaded_lines.empty() ) {
                std::string joined;
                for( size_t i = 0; i < loaded_lines.size(); ++i ) {
                    if( i > 0 ) {
                        joined += ", ";
                    }
                    joined += loaded_lines[i];
                }
                info.emplace_back( "AMMO", _( "Ammunition: " ), string_format( "<stat>%s</stat>", joined ) );
            }
        } else if( ccb::domains::items::has_ammo_data( *mod ) ) {
            info.emplace_back( "AMMO", _( "Ammunition: " ), string_format( "<stat>%s</stat>",
                               ccb::domains::items::ammo_data( *mod )->nname( mod->ammo_remaining() ) ) );
        }
    }
    if( ccb::domains::items::ammo_required( *( mod ) ) > 1 &&
        parts->test( iteminfo_parts::AMMO_TO_FIRE ) ) {
        info.emplace_back( "AMMO", _( "Ammunition consumed per shot: " ), "",
                           iteminfo::lower_is_better, ccb::domains::items::ammo_required( *( mod ) ) );
    }
    if( ccb::domains::items::get_gun_energy_drain( *( mod ) ) > 0_kJ &&
        parts->test( iteminfo_parts::AMMO_UPSCOST ) ) {
        info.emplace_back( "AMMO", _( "Energy per shot: " ), string_format( "<stat>%s</stat>",
                           units::display( ccb::domains::items::get_gun_energy_drain( *( mod ) ) ) ) );
    }
    if( ccb::domains::items::uses_firing_requirements( *( mod ) ) &&
        parts->test( iteminfo_parts::AMMO_TO_FIRE ) ) {
        const std::map<gun_mode_id, gun_mode> modes = ccb::domains::items::gun_all_modes( *( mod ) );
        std::set<gun_mode_id> printed;
        for( const std::pair<const gun_mode_id, gun_mode> &m : modes ) {
            if( !printed.insert( m.first ).second ) {
                continue;
            }
            const std::string per_shot =
                ccb::domains::items::format_consumption_requirements( *( mod ), std::string(), m.first, 1 );
            if( per_shot.empty() ) {
                continue;
            }
            info.emplace_back( "AMMO", string_format( _( "Per-shot consumption (%s): " ), m.second.tname() ),
                               string_format( "<stat>%s</stat>", per_shot ) );
        }
    }
}

void append_gun_modes_and_mods_info( const item &item_self, const item *mod, const item *loaded_mod,
                                     const islot_gun &gun, Character &player_character,
                                     std::vector<iteminfo> &info, const iteminfo_query *parts,
                                     const ccb::sim::WorldRuntime *world )
{
    if( parts->test( iteminfo_parts::GUN_AIMING_STATS ) ) {
        insert_separation_line( info );
        for( const aim_type &type : ccb::domains::character::get_aim_types( player_character, *mod ) ) {
            if( type.name.empty() || type.threshold == static_cast<int>( MAX_RECOIL ) ) {
                continue;
            }
            const std::string tag = "GUN_" + type.name;
            info.emplace_back( tag, string_format( "<info>%s</info>", type.name ) );
            int max_dispersion = ccb::domains::character::get_weapon_dispersion( player_character,
                                 *loaded_mod ).max();
            int range = range_with_even_chance_of_good_hit( max_dispersion + type.threshold );
            info.emplace_back( tag, _( "Even chance of good hit at range: " ), _( "<num>" ),
                               iteminfo::no_flags, range );
            int aim_mv = ccb::domains::character::gun_engagement_moves( player_character, *mod,
                         type.threshold );
            info.emplace_back( tag, _( "Time to reach aim level: " ), _( "<num> moves" ),
                               iteminfo::lower_is_better, aim_mv );
        }
    }
    if( parts->test( iteminfo_parts::GUN_FIRE_MODES ) ) {
        const std::map<gun_mode_id, gun_mode> fire_modes = ccb::domains::items::gun_all_modes( *( mod ) );
        std::vector<std::string> fm;
        for( const std::pair<const gun_mode_id, gun_mode> &e : fire_modes ) {
            if( e.second.target == ( &item_self ) && !e.second.melee() ) {
                fm.emplace_back( e.second.firing_label( e.second.tname() ) );
            }
        }
        if( !fm.empty() ) {
            insert_separation_line( info );
            info.emplace_back( "GUN", _( "<bold>Fire modes</bold>: " ) + enumerate_as_string( fm ) );
        }
    }
    if( !ccb::domains::items::magazine_integral( item_self ) &&
        parts->test( iteminfo_parts::GUN_ALLOWED_MAGAZINES ) ) {
        insert_separation_line( info );
        if( ccb::domains::items::uses_magazine( item_self ) ) {
            info.emplace_back( "DESCRIPTION",
                               ccb::domains::items::print_compatible_mags_or_flags( item_self, world ) );
        }
    }
    if( !gun.valid_mod_locations.empty() && parts->test( iteminfo_parts::DESCRIPTION_GUN_MODS ) ) {
        insert_separation_line( info );
        std::string mod_str = _( "<bold>Mods</bold>:" );
        std::map<gunmod_location, int> mod_locations = ccb::domains::items::get_mod_locations( item_self );
        int iternum = 0;
        mod_str += "\n";
        for( std::pair<const gunmod_location, int> &elem : mod_locations ) {
            if( iternum != 0 ) {
                mod_str += "\n";
            }
            const int free_slots = elem.second - ccb::domains::items::get_free_mod_locations( item_self,
                                   elem.first );
            mod_str += string_format( "<color_cyan># </color>%s:", elem.first.name() );
            for( const item *gmod : ccb::domains::items::gunmods( item_self ) ) {
                if( gmod->type->gunmod->location == elem.first ) {
                    mod_str += string_format( "\n    <stat>[</stat><color_light_green>● </color><stat>%s]</stat>",
                                              gmod->tname( 1, false ) );
                }
            }
            for( int i = free_slots + 1; i <= elem.second; i++ ) {
                if( i == free_slots + 1 && i <= elem.second ) {
                    mod_str += string_format( "\n   " );
                }
                mod_str += string_format( " <color_dark_gray>[-%s-]</color>", _( "empty" ) );
            }
            iternum++;
        }
        info.emplace_back( "DESCRIPTION", mod_str );
    }
    if( ccb::domains::items::casings_count( *( mod ) ) &&
        parts->test( iteminfo_parts::DESCRIPTION_GUN_CASINGS ) ) {
        insert_separation_line( info );
        std::string tmp_str = n_gettext( "Contains <stat>%i</stat> casing",
                                         "Contains <stat>%i</stat> casings",
                                         ccb::domains::items::casings_count( *( mod ) ) );
        info.emplace_back( "DESCRIPTION", string_format( tmp_str,
                           ccb::domains::items::casings_count( *( mod ) ) ) );
    }
    if( item_self.is_gun() && item_self.has_flag( flag_FIRE_TWOHAND ) &&
        parts->test( iteminfo_parts::DESCRIPTION_TWOHANDED ) ) {
        info.emplace_back( "DESCRIPTION", _( "This weapon needs <info>two free hands</info> to fire." ) );
    }
}

void append_gunmod_stat_modifiers( const item &item_self, const islot_gunmod &mod,
                                   std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    if( mod.dispersion != 0 && parts->test( iteminfo_parts::GUNMOD_DISPERSION ) ) {
        info.emplace_back( "GUNMOD", _( "Dispersion modifier: " ), "<num> MOA",
                           iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::show_plus,
                           mod.dispersion / 100.0 );
    }
    if( mod.sight_dispersion != -1 && parts->test( iteminfo_parts::GUNMOD_DISPERSION_SIGHT ) ) {
        info.emplace_back( "GUNMOD", _( "Sight dispersion: " ), "<num> MOA",
                           iteminfo::is_decimal | iteminfo::lower_is_better, mod.sight_dispersion / 100.0 );
    }
    if( mod.field_of_view > 0 && parts->test( iteminfo_parts::GUNMOD_FIELD_OF_VIEW ) ) {
        if( mod.field_of_view >= MAX_RECOIL ) {
            info.emplace_back( "GUNMOD", _( "Field of view: <good>No limit</good>" ) );
        } else {
            info.emplace_back( "GUNMOD", _( "Field of view: " ), "", iteminfo::no_flags, mod.field_of_view );
        }
    }
    if( mod.field_of_view > 0 && parts->test( iteminfo_parts::GUNMOD_AIM_SPEED_MODIFIER ) ) {
        info.emplace_back( "GUNMOD", _( "Aim speed modifier: " ), "",
                           iteminfo::no_flags, mod.aim_speed_modifier );
    }
    int total_damage = static_cast<int>( mod.damage.total_damage() );
    if( total_damage != 0 && parts->test( iteminfo_parts::GUNMOD_DAMAGE ) ) {
        info.emplace_back( "GUNMOD", _( "Damage: " ), "", iteminfo::show_plus, total_damage );
    }
    int pierce = get_ranged_pierce( mod );
    if( pierce != 0 && parts->test( iteminfo_parts::GUNMOD_ARMORPIERCE ) ) {
        info.emplace_back( "GUNMOD", _( "Armor-pierce: " ), "", iteminfo::show_plus, pierce );
    }
    if( mod.to_hit_mod != 0 && parts->test( iteminfo_parts::GUNMOD_TO_HIT_MODIFIER ) ) {
        info.emplace_back( "GUNMOD", _( "To-hit modifier: " ), "", iteminfo::show_plus, mod.to_hit_mod );
    }
    if( mod.range != 0 && parts->test( iteminfo_parts::GUNMOD_RANGE ) ) {
        info.emplace_back( "GUNMOD", _( "Range: " ), "",
                           iteminfo::show_plus | iteminfo::no_newline, mod.range );
    }
    if( mod.range_multiplier != 1.0f && parts->test( iteminfo_parts::GUNMOD_RANGE_MULTIPLIER ) ) {
        info.emplace_back( "GUNMOD", _( "Range Multiplier: " ), "",
                           iteminfo::is_decimal, mod.range_multiplier );
    }
    if( mod.handling != 0 && parts->test( iteminfo_parts::GUNMOD_HANDLING ) ) {
        info.emplace_back( "GUNMOD", _( "Handling modifier: " ), "", iteminfo::show_plus, mod.handling );
    }
    if( mod.loudness != 0 && parts->test( iteminfo_parts::GUNMOD_LOUDNESS_MODIFIER ) ) {
        info.emplace_back( "GUNMOD", _( "Loudness modifier: " ), "",
                           iteminfo::lower_is_better | iteminfo::show_plus, mod.loudness );
    }
    if( mod.loudness_multiplier != 1.0 && parts->test( iteminfo_parts::GUNMOD_LOUDNESS_MULTIPLIER ) ) {
        info.emplace_back( "GUNMOD", _( "Loudness multiplier: " ), "",
                           iteminfo::lower_is_better | iteminfo::is_decimal, mod.loudness_multiplier );
    }
    if( !item_self.type->mod->ammo_modifier.empty() && parts->test( iteminfo_parts::GUNMOD_AMMO ) ) {
        for( const ammotype &at : item_self.type->mod->ammo_modifier ) {
            info.emplace_back( "GUNMOD", string_format( _( "Ammo: <stat>%s</stat>" ), at->name() ) );
        }
    }
    if( mod.reload_modifier != 0 && parts->test( iteminfo_parts::GUNMOD_RELOAD ) ) {
        info.emplace_back( "GUNMOD", _( "Reload modifier: " ), _( "<num>%" ),
                           iteminfo::lower_is_better, mod.reload_modifier );
    }
    if( mod.min_str_required_mod > 0 && parts->test( iteminfo_parts::GUNMOD_STRENGTH ) ) {
        info.emplace_back( "GUNMOD", _( "Minimum strength required modifier: " ),
                           mod.min_str_required_mod );
    }
}

void append_gunmod_compatibility_info( const islot_gunmod &mod, std::vector<iteminfo> &info,
                                       const iteminfo_query *parts )
{
    if( !mod.add_mod.empty() && parts->test( iteminfo_parts::GUNMOD_ADD_MOD ) ) {
        insert_separation_line( info );
        std::string mod_loc_str = _( "<bold>Adds mod locations: </bold> " );
        int iternum = 0;
        for( const std::pair<const gunmod_location, int> &elem : mod.add_mod ) {
            if( iternum != 0 ) {
                mod_loc_str += "; ";
            }
            mod_loc_str += string_format( "<bold>%d</bold> %s", elem.second, elem.first.name() );
            iternum++;
        }
        mod_loc_str += ".";
        info.emplace_back( "GUNMOD", mod_loc_str );
    }
    insert_separation_line( info );
    if( parts->test( iteminfo_parts::GUNMOD_USEDON ) ) {
        std::set<std::string> used_on_translated;
        for( const gun_type_type &gtt : mod.usable ) {
            used_on_translated.emplace( string_format( "<info>%s</info>", gtt.name() ) );
        }
        info.emplace_back( "GUNMOD", _( "Used on: " ) + enumerate_as_string( used_on_translated ) );
    }
    if( parts->test( iteminfo_parts::GUNMOD_LOCATION ) ) {
        info.emplace_back( "GUNMOD", string_format( _( "Location: %s" ), mod.location.name() ) );
    }
    if( !mod.blacklist_slot.empty() && parts->test( iteminfo_parts::GUNMOD_BLACKLIST_SLOT ) ) {
        std::string mod_black_str = _( "<bold>Incompatible with gunmods: </bold> " );
        int iternum = 0;
        for( const gunmod_location &black : mod.blacklist_slot ) {
            if( iternum != 0 ) {
                mod_black_str += ", ";
            }
            mod_black_str += string_format( "%s", black.name() );
            iternum++;
        }
        mod_black_str += ".";
        info.emplace_back( "GUNMOD", mod_black_str );
    }
    if( !mod.blacklist_mod.empty() && parts->test( iteminfo_parts::GUNMOD_BLACKLIST_MOD ) ) {
        std::string mod_black_str = _( "<bold>Incompatible with slots: </bold> " );
        int iternum = 0;
        for( const itype_id &black : mod.blacklist_mod ) {
            if( iternum != 0 ) {
                mod_black_str += ", ";
            }
            mod_black_str += string_format( "%s", black->nname( 1 ) );
            iternum++;
        }
        mod_black_str += ".";
        info.emplace_back( "GUNMOD", mod_black_str );
    }
}

} // namespace

void ccb::domains::items::gun_info( const item &item_self, const item *mod,
                                    std::vector<iteminfo> &info,
                                    const iteminfo_query *parts, int /* batch */, bool /* debug */,
                                    const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    const islot_gun &gun = *mod->type->gun;
    const Skill &skill = *ccb::domains::items::gun_skill( *( mod ) );
    const item *loaded_mod = mod;
    item tmp;
    const itype *curammo = nullptr;
    if( !resolve_gun_info_ammo( item_self, mod, info, parts, tmp, loaded_mod, curammo ) ) {
        return;
    }
    Character &player_character = world->u();
    append_gun_damage_and_range_info( mod, loaded_mod, gun, curammo, player_character, info, parts );
    append_gun_handling_info( mod, loaded_mod, tmp, skill, player_character, info, parts, world );
    append_gun_magazine_capacity_info( item_self, mod, info, parts, world );
    append_gun_ammo_usage_info( mod, info, parts );
    append_gun_modes_and_mods_info( item_self, mod, loaded_mod, gun, player_character, info, parts,
                                    world );
}

void ccb::domains::items::gunmod_info( const item &item_self, std::vector<iteminfo> &info,
                                       const iteminfo_query *parts, int /* batch */, bool /* debug */ )
{
    if( !item_self.is_gunmod() ) {
        return;
    }
    const islot_gunmod &mod = *item_self.type->gunmod;
    if( item_self.is_gun() && parts->test( iteminfo_parts::DESCRIPTION_GUNMOD ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This mod <info>must be attached to a gun</info>, "
                              "it can not be fired separately." ) );
    }
    if( item_self.has_flag( flag_REACH_ATTACK ) &&
        parts->test( iteminfo_parts::DESCRIPTION_GUNMOD_REACH ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "When attached to a gun, <good>allows</good> making "
                              "<info>reach melee attacks</info> with it." ) );
    }
    if( item_self.is_gunmod() && item_self.has_flag( flag_DISABLE_SIGHTS ) &&
        parts->test( iteminfo_parts::DESCRIPTION_GUNMOD_DISABLESSIGHTS ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This mod <bad>obscures sights</bad> of the base weapon." ) );
    }
    if( item_self.is_gunmod() && item_self.has_flag( flag_CONSUMABLE ) &&
        parts->test( iteminfo_parts::DESCRIPTION_GUNMOD_CONSUMABLE ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This mod might <bad>suffer wear</bad> when firing the base weapon." ) );
    }
    append_gunmod_stat_modifiers( item_self, mod, info, parts );
    append_gunmod_compatibility_info( mod, info, parts );
}

