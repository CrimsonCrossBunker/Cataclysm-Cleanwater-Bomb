#include "domains/systems/cata_assert.h"
#include "domains/creatures/mon_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/dialogue/talker_monster.h"
#include "domains/items/item_armor_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_monster_armor( "monster_armor" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const material_id material_bone( "bone" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_iron( "iron" );
static const material_id material_steel( "steel" );
static const material_id material_veggy( "veggy" );
static const trait_id trait_INATTENTIVE( "INATTENTIVE" );

static const std::map<creature_size, translation> size_names {
    { creature_size::tiny, to_translation( "size adj", "tiny" ) },
    { creature_size::small, to_translation( "size adj", "small" ) },
    { creature_size::medium, to_translation( "size adj", "medium" ) },
    { creature_size::large, to_translation( "size adj", "large" ) },
    { creature_size::huge, to_translation( "size adj", "huge" ) },
};

static const std::map<monster_attitude, std::pair<std::string, color_id>> attitude_names {
    {monster_attitude::MATT_FRIEND, {translate_marker( "Friendly." ), def_h_white}},
    {monster_attitude::MATT_FPASSIVE, {translate_marker( "Passive." ), def_h_white}},
    {monster_attitude::MATT_FLEE, {translate_marker( "Fleeing!" ), def_c_green}},
    {monster_attitude::MATT_FOLLOW, {translate_marker( "Tracking." ), def_c_yellow}},
    {monster_attitude::MATT_IGNORE, {translate_marker( "Ignoring." ), def_c_light_gray}},
    {monster_attitude::MATT_ATTACK, {translate_marker( "Hostile!" ), def_c_red}},
    {monster_attitude::MATT_NULL, {translate_marker( "BUG: Behavior unnamed." ), def_h_red}},
};


std::string monster::get_name() const
{
    return name( 1 );
}

std::string monster::name( unsigned int quantity ) const
{
    if( !type ) {
        debugmsg( "monster::name empty type!" );
        return std::string();
    }
    std::string result = type->nname( quantity );
    if( !nickname.empty() ) {
        return nickname;
    }
    if( !unique_name.empty() ) {
        //~ %1$s: monster name, %2$s: unique name
        result = string_format( pgettext( "unique monster name", "%1$s: %2$s" ),
                                result, unique_name );
    }
    if( !mission_fused.empty() ) {
        //~ name when a monster fuses with a mission target
        result = string_format( pgettext( "fused mission monster", "*%s" ), result );
    }
    return result;
}

// TODO: MATERIALS put description in materials.json?
std::string ccb::domains::creatures::name_with_armor( const monster &mon )
{
    std::string ret;
    if( mon.made_of( material_iflesh ) ) {
        ret = _( "carapace" );
    } else if( mon.made_of( material_veggy ) ) {
        ret = _( "thick bark" );
    } else if( mon.made_of( material_bone ) ) {
        ret = _( "exoskeleton" );
    } else if( mon.made_of( material_flesh ) || mon.made_of( material_hflesh ) ) {
        ret = _( "thick hide" );
    } else if( mon.made_of( material_iron ) || mon.made_of( material_steel ) ) {
        ret = _( "armor plating" );
    } else if( mon.made_of( phase_id::LIQUID ) ) {
        ret = _( "dense jelly mass" );
    } else {
        ret = _( "armor" );
    }
    if( mon.has_effect( effect_monster_armor ) && !mon.inv.empty() ) {
        for( const item &armor : mon.inv ) {
            if( ccb::domains::items::is_pet_armor( armor,  true ) ) {
                ret += string_format( _( "wearing %1$s" ), armor.tname( 1 ) );
                break;
            }
        }
    }

    return ret;
}

std::string monster::disp_name( bool possessive, bool capitalize_first ) const
{
    if( !possessive ) {
        return string_format( capitalize_first ? _( "The %s" ) : _( "the %s" ), name() );
    } else {
        return string_format( capitalize_first ? _( "The %s's" ) : _( "the %s's" ), name() );
    }
}

std::string monster::skin_name() const
{
    return ccb::domains::creatures::name_with_armor( *this );
}

void monster::get_HP_Bar( nc_color &color, std::string &text ) const
{
    std::tie( text, color ) = ::get_hp_bar( hp, type->hp, true );
}

std::pair<std::string, nc_color> monster::get_attitude() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    const Character *const pc = wr != nullptr ? wr->primary_character() : nullptr;
    const auto att = attitude_names.at( attitude( pc ) );
    return {
        _( att.first ),
        all_colors.get( att.second )
    };
}

static std::pair<std::string, nc_color> hp_description( int cur_hp, int max_hp )
{
    std::string damage_info;
    nc_color col;
    if( cur_hp >= max_hp ) {
        damage_info = _( "It is uninjured." );
        col = c_green;
    } else if( cur_hp >= max_hp * 0.8 ) {
        damage_info = _( "It is lightly injured." );
        col = c_light_green;
    } else if( cur_hp >= max_hp * 0.6 ) {
        damage_info = _( "It is moderately injured." );
        col = c_yellow;
    } else if( cur_hp >= max_hp * 0.3 ) {
        damage_info = _( "It is heavily injured." );
        col = c_yellow;
    } else if( cur_hp >= max_hp * 0.1 ) {
        damage_info = _( "It is severely injured." );
        col = c_light_red;
    } else {
        damage_info = _( "It is nearly dead!" );
        col = c_red;
    }

    if( debug_mode ) {
        damage_info += "  ";
        damage_info += string_format( _( "%1$d/%2$d HP" ), cur_hp, max_hp );
    }

    return std::make_pair( damage_info, col );
}

namespace
{
std::string speed_description_for_character( const Character &ply, float mon_speed_rating,
        bool immobile, const speed_description_id &speed_desc )
{
    if( speed_desc.is_null() || !speed_desc.is_valid() ) {
        return std::string();
    }

    double player_runcost = ccb::domains::character::run_cost( ply,  100 );
    if( player_runcost <= 0.00 ) {
        player_runcost = 0.01f;
    }

    // tpt = tiles per turn
    const double player_tpt = ply.get_speed() / player_runcost;
    double ratio_tpt = player_tpt == 0.00 ?
                       100.00 : mon_speed_rating / player_tpt;
    ratio_tpt *= immobile ? 0.00 : 1.00;

    for( const speed_description_value &speed_value : speed_desc->values() ) {
        if( ratio_tpt >= speed_value.value() ) {
            return random_entry( ply.world(),  speed_value.descriptions(), translation() ).translated();
        }
    }

    return std::string();
}
} // namespace

std::string monster::speed_description( const Character &ply,
                                        float mon_speed_rating,
                                        bool immobile,
                                        const speed_description_id &speed_desc )
{
    return speed_description_for_character( ply, mon_speed_rating, immobile, speed_desc );
}

namespace
{

struct monster_debug_snapshot {
    int upgrade_time;
    const std::map<std::string, mon_special_attack, std::less<>> &special_attacks;
    const std::optional<time_point> &baby_timer;
    bool reproduces;
    const std::optional<time_point> &biosig_timer;
    bool biosignatures;
    const std::optional<time_point> &lifespan_end;
};

void append_monster_status_description( const monster &mon, const map &here, Character &pc,
                                        int cur_hp, std::vector<std::string> &tmp )
{
    const ccb::sim::WorldRuntime *const wr = mon.world() != nullptr ? mon.world() :
            ( here.world() != nullptr ? here.world() : pc.world() );
    if( options_manager::get_option<bool>( wr != nullptr ? wr->options() : nullptr,
                                           "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman = ( wr != nullptr && wr->worlds() != nullptr ) ?
                                        &wr->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( mon.type->src, mman );
        if( !origin.empty() ) {
            tmp.emplace_back( origin );
            tmp.emplace_back( "--" );
        }
    }
    if( debug_mode ) {
        tmp.emplace_back( colorize( mon.type->id.str(), c_white ) );

        const std::vector<std::pair<std::string, std::string>> overlays = mon.get_overlay_ids();
        const std::string overlay_str = enumerate_as_string(
                                            overlays.begin(), overlays.end(),
        []( const std::pair<std::string, std::string> &overlay ) {
            return overlay.second.empty() ? overlay.first : overlay.first + "_" + overlay.second;
        } );
        if( overlay_str.empty() ) {
            tmp.emplace_back( colorize( _( "Overlays: none" ), c_white ) );
        } else {
            tmp.emplace_back( colorize( _( "Overlays: " ), c_white ) + overlay_str );
        }
    }

    nc_color bar_color = c_white;
    std::string bar_str;
    mon.get_HP_Bar( bar_color, bar_str );
    std::string hpbar = colorize( bar_str, bar_color ) +
                        colorize( std::string( 5 - utf8_width( bar_str ), '.' ), c_white );
    const bool player_knows = !pc.has_trait( trait_INATTENTIVE );
    const std::pair<std::string, nc_color> att = mon.get_attitude();

    std::string att_colored = colorize( att.first, att.second );

    tmp.emplace_back( string_format( _( "This is a %s %s. %s" ), hpbar, colorize( mon.name(),
                                     mon.basic_symbol_color() ), player_knows ? att_colored : std::string() ) );
    tmp.emplace_back( "--" );

    std::string difficulty_str;
    if( debug_mode ) {
        difficulty_str = _( "Difficulty " ) + std::to_string( mon.type->get_total_difficulty() );
    } else {
        difficulty_str = mon.type->get_difficulty_description();
    }
    tmp.emplace_back( difficulty_str );

    std::string eff = ccb::domains::creatures::get_effect_status( mon );
    if( !eff.empty() ) {
        tmp.emplace_back( string_format( _( "<stat>It is %s.</stat>" ), eff ) );
    }

    bool sees_player = mon.sees( here, pc );
    std::string senses_str = sees_player ? colorize( _( "Can see to your current location" ), c_red ) :
                             colorize( _( "Can't see to your current location" ), c_green );
    tmp.emplace_back( senses_str );

    const std::pair<std::string, nc_color> hp_bar = hp_description( cur_hp, mon.type->hp );
    tmp.emplace_back( colorize( hp_bar.first, hp_bar.second ) );

    const std::string speed_desc = speed_description_for_character(
                                       pc, mon.speed_rating(),
                                       mon.has_flag( mon_flag_IMMOBILE ) || mon.has_flag( json_flag_CANNOT_MOVE ),
                                       mon.type->speed_desc );
    tmp.emplace_back( speed_desc );

    // Print "taming" food information
    if( !mon.type->petfood.food.empty() ) {
        tmp.emplace_back( colorize( _( "Seems to be familiar with people and could be tamed with:" ),
                                    c_light_blue ) );

        for( std::string food_category : mon.type->petfood.food ) {
            std::vector<const itype *> food_items = Item_factory::find( [&]( const itype & t ) {
                return t.use_methods.count( "PETFOOD" ) && t.comestible &&
                       t.comestible->petfood.count( food_category );
            } );
            for( const itype *food_item_type : food_items ) {
                tmp.emplace_back( colorize( food_item_type->nname( 1 ), c_white ) );
            }
        }
    }

    tmp.emplace_back( "--" );
    tmp.emplace_back( string_format( "<dark>%s</dark>", mon.type->get_description() ) );
    tmp.emplace_back( "--" );
    if( !mon.mission_fused.empty() ) {
        // Mission monsters fused into this monster
        const std::string fused_desc = string_format( _( "Parts of %s protrude from its body." ),
                                       enumerate_as_string( mon.mission_fused ) );
        tmp.emplace_back( string_format( "<dark>%s</dark>", fused_desc ) );
        tmp.emplace_back( "--" );
    }
}

void append_monster_traits_description( const monster &mon, std::vector<std::string> &tmp )
{
    tmp.emplace_back( string_format( _( "It is %s in size." ),
                                     size_names.at( mon.get_size() ) ) );

    std::vector<std::string> types = mon.type->species_descriptions();
    if( mon.type->has_flag( mon_flag_ANIMAL ) ) {
        types.emplace_back( _( "an animal" ) );
    }
    if( !types.empty() ) {
        tmp.emplace_back( string_format( _( "It is %s." ),
                                         enumerate_as_string( types ) ) );
    }

    using flag_description = std::pair<const mon_flag_id, std::string>;
    const auto describe_flags = [&mon, &tmp](
                                    std::string_view format,
                                    const std::vector<flag_description> &flags_names,
    const std::string &if_empty = "" ) {
        std::string flag_descriptions = enumerate_as_string( flags_names.begin(),
        flags_names.end(), [&mon]( const flag_description & fd ) {
            return mon.type->has_flag( fd.first ) ? fd.second : "";
        } );
        if( !flag_descriptions.empty() ) {
            tmp.emplace_back( string_format( format, flag_descriptions ) );
        } else if( !if_empty.empty() ) {
            tmp.emplace_back( if_empty );
        }
    };

    using property_description = std::pair<bool, std::string>;
    const auto describe_properties = [&tmp](
                                         std::string_view format,
                                         const std::vector<property_description> &property_names,
    const std::string &if_empty = "" ) {
        std::string property_descriptions = enumerate_as_string( property_names.begin(),
        property_names.end(), []( const property_description & pd ) {
            return pd.first ? pd.second : "";
        } );
        if( !property_descriptions.empty() ) {
            tmp.emplace_back( string_format( format, property_descriptions ) );
        } else if( !if_empty.empty() ) {
            tmp.emplace_back( if_empty );
        }
    };

    describe_flags( _( "It has the following senses: %s." ), {
        {mon_flag_HEARS, pgettext( "Hearing as sense", "hearing" )},
        {mon_flag_SEES, pgettext( "Sight as sense", "sight" )},
        {mon_flag_SMELLS, pgettext( "Smell as sense", "smell" )},
    }, _( "It doesn't have senses." ) );

    describe_properties( _( "It can %s." ), {
        {mon.swims(), pgettext( "Swim as an action", "swim" )},
        {mon.flies(), pgettext( "Fly as an action", "fly" )},
        {mon.can_dig(), pgettext( "Dig as an action", "dig" )},
        {mon.climbs(), pgettext( "Climb as an action", "climb" )}
    } );

    describe_flags( _( "<bad>In fight it can %s.</bad>" ), {
        {mon_flag_GRABS, pgettext( "Grab as an action", "grab" )},
        {mon_flag_VENOM, pgettext( "Poison as an action", "poison" )},
        {mon_flag_PARALYZEVENOM, pgettext( "Paralyze as an action", "paralyze" )}
    } );

    if( !mon.type->has_flag( mon_flag_NOHEAD ) ) {
        tmp.emplace_back( _( "It has a head." ) );
    }
}

void append_monster_debug_description( const monster &mon, const monster_debug_snapshot &dbg,
                                       std::vector<std::string> &tmp )
{
    tmp.emplace_back( "--" );

    tmp.emplace_back( string_format( _( "Current Speed: %1$d" ), mon.get_speed() ) );
    tmp.emplace_back( string_format( _( "Anger: %1$d" ), mon.anger ) );
    tmp.emplace_back( string_format( _( "Friendly: %1$d" ), static_cast<int>( mon.friendly ) ) );
    tmp.emplace_back( string_format( _( "Morale: %1$d" ), mon.morale ) );
    if( mon.aggro_character ) {
        tmp.emplace_back( string_format( _( "<color_red>Aggressive towards characters</color>" ) ) );
    }

    const time_duration current_time = calendar::now( mon.world() ) - calendar::turn_zero;
    tmp.emplace_back( string_format( _( "Current Time: Turn %1$d  |  Day: %2$d" ),
                                     to_turns<int>( current_time ),
                                     to_days<int>( current_time ) ) );

    tmp.emplace_back( string_format( _( "Upgrade time: %1$d (turns left %2$d) %3$s" ),
                                     dbg.upgrade_time,
                                     to_turns<int>( time_duration::from_days( dbg.upgrade_time ) - current_time ),
                                     mon.can_upgrade() ? "" : _( "<color_red>(can't upgrade)</color>" ) ) );

    if( !dbg.special_attacks.empty() ) {
        std::string sattack_str = string_format( _( "%d special attack(s): " ),
                                  dbg.special_attacks.size() );
        for( const auto &attack : dbg.special_attacks ) {
            sattack_str += string_format( _( "%s, cooldown %d; " ), attack.first.c_str(),
                                          attack.second.cooldown );
        }
        tmp.emplace_back( sattack_str );
    }

    if( dbg.baby_timer.has_value() ) {
        tmp.emplace_back( string_format( _( "Reproduce time: %1$d (turns left %2$d) %3$s" ),
                                         to_turn<int>( dbg.baby_timer.value() ),
                                         to_turn<int>( dbg.baby_timer.value() - current_time ),
                                         dbg.reproduces ? "" : _( "<color_red>(can't reproduce)</color>" ) ) );
    }

    if( dbg.biosig_timer.has_value() ) {
        tmp.emplace_back( string_format( _( "Biosignature time: %1$d (turns left %2$d) %3$s" ),
                                         to_turn<int>( dbg.biosig_timer.value() ),
                                         to_turn<int>( dbg.biosig_timer.value() - current_time ),
                                         dbg.biosignatures ? "" : _( "<color_red>(no biosignature)</color>" ) ) );
    }

    if( dbg.lifespan_end.has_value() ) {
        tmp.emplace_back( string_format( _( "Lifespan end time: %1$d (turns left %2$d)" ),
                                         to_turn<int>( dbg.lifespan_end.value() ),
                                         to_turn<int>( dbg.lifespan_end.value() - current_time ) ) );
    } else {
        tmp.emplace_back( "Lifespan end time: n/a <color_yellow>(indefinite)</color>" );
    }

    if( !mon.type->weakpoints.weakpoint_list.empty() ) {
        tmp.emplace_back( colorize( "weakpoints:", c_white ) );
        for( const weakpoint &wp : mon.type->weakpoints.weakpoint_list ) {
            tmp.emplace_back( string_format( "%s - coverage %.3f", wp.id, wp.coverage ) );
        }
    }

    const std::vector<std::reference_wrapper<const effect>> all_effects = mon.get_effects();
    if( !all_effects.empty() ) {
        tmp.emplace_back( "Applied effects:" );
        for( const effect &eff : all_effects ) {
            const std::string is_permanent = eff.is_permanent() ? "(permanent)" : "";
            tmp.emplace_back( string_format( "%s [%d] (%s) %s", eff.get_id().c_str(),
                                             eff.get_intensity(),
                                             to_string_writable( eff.get_duration() ),
                                             is_permanent ) );
        }
    }
}

} // namespace

std::vector<std::string> monster::extended_description() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                 wr->primary_character() != nullptr );
    const map &here = wr->current_map();
    Character &pc = wr->player();

    std::vector<std::string> tmp;
    // Reserve the number of elements we know we will need.
    // Likely we will need more, but it's best to leave that to
    // exponential growth.
    tmp.reserve( 12 );

    append_monster_status_description( *this, here, pc, hp, tmp );
    append_monster_traits_description( *this, tmp );

    if( debug_mode ) {
        const monster_debug_snapshot dbg{
            upgrade_time, special_attacks, baby_timer, reproduces,
            biosig_timer, biosignatures, lifespan_end
        };
        append_monster_debug_description( *this, dbg, tmp );
    }

    std::vector<std::string> ret;
    ret.reserve( tmp.size() );
    for( const std::string &s : tmp ) {
        ret.emplace_back( replace_colors( s ) );
    }

    return ret;
}

const std::string &monster::symbol() const
{
    return type->sym;
}

nc_color monster::basic_symbol_color() const
{
    return type->color;
}

nc_color monster::symbol_color() const
{
    return ccb::domains::creatures::color_with_effects( *this );
}

bool monster::is_symbol_highlighted() const
{
    return friendly != 0;
}

nc_color ccb::domains::creatures::color_with_effects( const monster &mon )
{
    nc_color ret = mon.type->color;
    if( mon.has_effect( effect_beartrap ) || mon.has_effect( effect_stunned ) ||
        mon.has_effect( effect_psi_stunned ) || mon.has_effect( effect_downed ) ||
        mon.has_effect( effect_tied ) ||
        mon.has_effect( effect_lightsnare ) || mon.has_effect( effect_heavysnare ) ) {
        ret = hilite( ret );
    }
    if( mon.has_effect( effect_pacified ) ) {
        ret = invert_color( ret );
    }
    if( mon.has_effect( effect_onfire ) ) {
        ret = red_background( ret );
    }
    return ret;
}

ccb::sim::ActorCapabilities monster::capabilities() const
{
    if( type == nullptr ) {
        return ccb::sim::ActorCapabilities::for_monster( false, false, false, false, false );
    }
    return ccb::sim::ActorCapabilities::for_monster(
               has_flag( mon_flag_CAN_OPEN_DOORS ),
               has_flag( mon_flag_CLIMBS ),
               has_flag( mon_flag_SWIMS ) || has_flag( mon_flag_AQUATIC ),
               has_flag( mon_flag_BASHES ),
               has_flag( mon_flag_FLIES ) );
}

std::unique_ptr<talker> monster::make_talker()
{
    return std::make_unique<talker_monster>( this );
}

std::unique_ptr<const_talker> monster::make_const_talker() const
{
    return std::make_unique<talker_monster_const>( this );
}

std::optional<mtype_id> monster::monster_type_id() const
{
    if( type == nullptr || !is_monster() ) {
        return std::nullopt;
    }
    return type->id;
}

std::optional<uint64_t> monster::ensure_monster_uid()
{
    ensure_uid();
    return static_cast<uint64_t>( uid().get_value() );
}

std::string_view monster::creature_bodytype() const
{
    return type != nullptr ? std::string_view( type->bodytype ) : std::string_view();
}

void monster::bind_monster_as_ally( monster &victim ) const
{
    ccb::domains::creatures::make_ally( victim,  *this );
}

void Character::bind_monster_as_ally( monster &victim ) const
{
    victim.friendly = -1;
}

void monster::make_friendly_to_player( const int duration )
{
    friendly = duration;
}

bool monster::can_converse_with_player() const
{
    return has_flag( mon_flag_CONVERSATION ) && !type->chat_topics.empty();
}

std::string monster::stack_display_name() const
{
    return get_name();
}

bool monster::is_hostile_monster_to( const Character &ch ) const
{
    return attitude( &ch ) == MATT_ATTACK;
}

bool monster::is_monster_of_species( const species_id &spec ) const
{
    return spec.is_empty() || in_species( spec );
}

void monster::suppress_corpse_and_death_message()
{
    death_drops = false;
    no_corpse_quiet = true;
}

namespace ccb::internal::mon_split
{
void react_to_friend_event( const monster &subject, map &here, const Creature *instigator,
                            const mon_trigger trigger, const char *message )
{
    const ccb::sim::WorldRuntime *const rt = subject.world() != nullptr ? subject.world() :
            here.world();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    const int light = ccb::domains::game::light_level( *rt, subject.posz() );
    const tripoint_bub_ms position = subject.pos_bub( here );
    const auto react = [&]( monster & observer ) {
        const bool anger = observer.type->has_anger_trigger( trigger );
        const bool fear = !anger && observer.type->has_fear_trigger( trigger );
        const bool placate = !anger && !fear && observer.type->has_placate_trigger( trigger );
        if( !( anger || fear || placate ) ||
            observer.faction->attitude( subject.faction ) != MFA_FRIENDLY ||
            !here.sees( observer.pos_bub( here ), position, light ) ) {
            return;
        }
        // Preserve the original priority and the character aggression side effect.
        if( anger ) {
            observer.anger += 15;
            if( instigator != nullptr && instigator->triggers_monster_character_aggro() ) {
                add_msg_debug( debugmode::DF_MONSTER, message, observer.name(), subject.name() );
                observer.aggro_character = true;
            }
        } else if( fear ) {
            observer.morale -= 15;
        } else {
            observer.anger -= 15;
        }
    };
    std::vector<shared_ptr_fast<monster>> candidates;
    // The spatial query covers MAX_VIEW_DISTANCE in XY. Unlimited or longer
    // map visibility must retain the full traversal; Z and LoS stay live.
    if( light >= 0 && light <= MAX_VIEW_DISTANCE &&
        rt->creatures()->nearby_monster_targets( subject.pos_abs(), candidates ) ) {
        for( const auto &candidate : candidates ) {
            if( !candidate->is_dead() ) {
                react( *candidate );
            }
        }
    } else {
        for( monster &observer : rt->creatures()->all_monsters() ) {
            react( observer );
        }
    }
}
} // namespace ccb::internal::mon_split
