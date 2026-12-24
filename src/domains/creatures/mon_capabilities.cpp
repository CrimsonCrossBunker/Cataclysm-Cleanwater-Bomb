#include "mon_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/map/map_destruction_ops.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_electric( "electric" );
static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_absorbed_electric( "absorbed_electric" );
static const efftype_id effect_badpoison( "badpoison" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_disarmed( "disarmed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_eff_monster_immune_to_telepathy( "eff_monster_immune_to_telepathy" );
static const efftype_id effect_maimed_arm( "maimed_arm" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_paralyzepoison( "paralyzepoison" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tpollen( "tpollen" );
static const efftype_id effect_venom_dmg( "venom_dmg" );
static const efftype_id effect_venom_player1( "venom_player1" );
static const efftype_id effect_venom_player2( "venom_player2" );
static const efftype_id effect_venom_weaken( "venom_weaken" );
static const efftype_id effect_webbed( "webbed" );
static const efftype_id effect_weather_cold( "weather_cold" );
static const efftype_id effect_weather_torpor( "weather_torpor" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_DISABLE_FLIGHT( "DISABLE_FLIGHT" );
static const material_id material_flesh( "flesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_steel( "steel" );
static const material_id material_stone( "stone" );
static const species_id species_CYBORG( "CYBORG" );
static const species_id species_HORROR( "HORROR" );
static const species_id species_LEECH_PLANT( "LEECH_PLANT" );
static const species_id species_MIGO( "MIGO" );
static const species_id species_NETHER( "NETHER" );
static const species_id species_PLANT( "PLANT" );
static const species_id species_PSI_NULL( "PSI_NULL" );
static const species_id species_ROBOT( "ROBOT" );
static const species_id species_ZOMBIE( "ZOMBIE" );
static const species_id species_nether_player_hate( "nether_player_hate" );

bool monster::avoid_trap( const tripoint_bub_ms & /* pos */, const trap &tr ) const
{
    // The trap position is not used, monsters are to stupid to remember traps. Actually, they do
    // not even see them.
    // Traps are on the ground, digging monsters go below, fliers and climbers go above.
    if( digging() || flies() ) {
        return true;
    }

    if( type->trap_avoids.count( tr.id ) > 0 ) {
        return true;
    }

    return dice( world(),  3, type->sk_dodge + 1 ) >= dice( world(),  3, tr.get_avoidance() );
}

bool monster::has_flag( const mon_flag_id &f ) const
{
    return type->has_flag( f );
}

bool monster::has_flag( const flag_id &f ) const
{
    mon_flag_str_id checked( f.c_str() );
    add_msg_debug( debugmode::DF_MONSTER,
                   "Monster %s checked for flag %s", name(),
                   f.c_str() );
    if( checked.is_valid() ) {
        return has_flag( checked );
    } else {
        return has_effect_with_flag( f );
    }
}

bool monster::can_see() const
{
    return has_flag( mon_flag_SEES ) && !effect_cache[VISION_IMPAIRED];
}

bool monster::can_hear() const
{
    return has_flag( mon_flag_HEARS ) && !has_effect( effect_deaf );
}

bool monster::can_submerge() const
{
    return ( has_flag( mon_flag_NO_BREATHE ) || swims() || has_flag( mon_flag_AQUATIC ) ) &&
           !has_flag( mon_flag_ELECTRONIC );
}

bool monster::can_drown() const
{
    return !swims() && !has_flag( mon_flag_AQUATIC ) &&
           !has_flag( mon_flag_NO_BREATHE ) && !flies();
}

bool monster::can_climb() const
{
    return climbs() || flies();
}

bool monster::digging() const
{
    return digs() || ( can_dig() && underwater );
}

bool monster::can_dig() const
{
    return has_flag( mon_flag_CAN_DIG );
}

bool monster::digs() const
{
    return has_flag( mon_flag_DIGS ) || type->move_skills.dig.has_value() ;
}

int ccb::domains::creatures::get_dig_mod( const monster &mon )
{
    if( mon.type->move_skills.dig.has_value() ) {
        int percentile = mon.type->move_skills.dig.value() * ( move_skills_data::max_movemod_penalty / 10 );
        return move_skills_data::max_movemod_penalty - percentile;
    } else if( mon.has_flag( mon_flag_DIGS ) || mon.has_flag( mon_flag_CAN_DIG ) ) {
        return 1;
    }

    // cannot dig
    return -1;
}

int ccb::domains::creatures::dig_skill( const monster &mon )
{
    return mon.type->move_skills.dig.value_or( mon.has_flag( mon_flag_DIGS ) ||
            mon.has_flag( mon_flag_CAN_DIG ) ? 9 : -1 );
}

bool monster::flies() const
{
    return has_flag( mon_flag_FLIES ) && !has_effect_with_flag( json_flag_DISABLE_FLIGHT );
}

bool monster::climbs() const
{
    return has_flag( mon_flag_CLIMBS ) || type->move_skills.climb.has_value();
}

int ccb::domains::creatures::climb_skill( const monster &mon )
{
    return mon.type->move_skills.climb.value_or( mon.has_flag( mon_flag_CLIMBS ) ? 9 : -1 );
}


int ccb::domains::creatures::get_climb_mod( const monster &mon )
{
    if( mon.type->move_skills.climb.has_value() ) {
        int percentile = mon.type->move_skills.climb.value() * ( move_skills_data::max_movemod_penalty /
                         10 );
        return move_skills_data::max_movemod_penalty - percentile;
    } else if( mon.has_flag( mon_flag_CLIMBS ) ) {
        // only for backwards compatibility. In future move away from flags
        return 1;
    }

    // cannot climb
    return -1;
}

bool monster::swims() const
{
    return has_flag( mon_flag_SWIMS ) || has_flag( mon_flag_AQUATIC ) ||
           type->move_skills.swim.has_value();
}

int ccb::domains::creatures::swim_skill( const monster &mon )
{
    if( mon.type->move_skills.swim.has_value() ) {
        return mon.type->move_skills.swim.value();
    } else if( mon.has_flag( mon_flag_SWIMS ) ) {
        // Backwardscompatibility only
        return 10;
    } else if( mon.has_flag( mon_flag_AQUATIC ) ) {
        // arbitrary value, if a specific speed is desired, use move_skills
        return 6;
    }
    return -1;
}

int ccb::domains::creatures::get_swim_mod( const monster &mon )
{
    if( mon.type->move_skills.swim.has_value() ) {
        int percentile = mon.type->move_skills.swim.value() * ( move_skills_data::max_movemod_penalty /
                         10 );
        return move_skills_data::max_movemod_penalty - percentile;

    } else if( mon.has_flag( mon_flag_SWIMS ) ) {
        // only for backwards compatibility. In future move away from flags
        // vanilla fish have fastest possible swimspeed
        return 0;
    } else if( mon.can_submerge() ) {
        // monsters that can submerge can walk underwater. Simulated with min swimskill
        return move_skills_data::max_movemod_penalty;
    }

    // cannot swim
    return -1;
}

bool monster::can_act() const
{
    return moves > 0 && !ccb::domains::creatures::is_weather_frozen( *this ) &&
           !ccb::domains::creatures::is_weather_dormant( *this ) &&
           ( effects->empty() ||
             ( !has_effect( effect_stunned ) && !has_effect( effect_psi_stunned ) &&
               !has_effect( effect_downed ) && !has_effect( effect_webbed ) ) );
}

int monster::sight_range( const float light_level ) const
{
    // Non-aquatic monsters can't see much when submerged
    if( ccb::domains::creatures::is_weather_frozen( *this ) ||
        ccb::domains::creatures::is_weather_dormant( *this ) || !can_see() ||
        effect_cache[VISION_IMPAIRED] ||
        ( underwater && !swims() && !has_flag( mon_flag_AQUATIC ) && !digging() ) ) {
        return 1;
    }
    const float default_daylight = default_daylight_level();
    const float light = std::clamp( light_level, 0.0f, default_daylight );
    int range = ( light * type->vision_day + ( default_daylight - light ) *
                  type->vision_night ) / default_daylight;

    range = calculate_by_enchantment( range, enchant_vals::mod::VISION_RANGE, true );
    if( get_effect_int( effect_weather_cold ) == 1 || get_effect_int( effect_weather_torpor ) == 1 ) {
        range = std::max( 1, range * 3 / 4 );
    }

    return range;
}

bool monster::made_of( const material_id &m ) const
{
    return type->made_of( m );
}

bool monster::made_of_any( const std::set<material_id> &ms ) const
{
    return type->made_of_any( ms );
}

bool ccb::domains::creatures::shearable( const monster &mon )
{
    return mon.type->shearing.valid();
}

bool monster::made_of( phase_id p ) const
{
    return type->phase == p;
}

bool monster::is_pet() const
{
    return friendly == -1 && has_effect( effect_pet );
}

bool ccb::domains::creatures::is_pet_follow( const monster &mon )
{
    return mon.is_pet() && !mon.has_flag( mon_flag_PET_WONT_FOLLOW );
}

bool ccb::domains::creatures::has_intelligence( const monster &mon )
{
    return mon.has_flag( mon_flag_PATH_AVOID_FALL ) ||
           mon.has_flag( mon_flag_PATH_AVOID_FIRE ) ||
           mon.has_flag( mon_flag_PATH_AVOID_DANGER ) ||
           mon.has_flag( mon_flag_PRIORITIZE_TARGETS ) ||
           mon.get_pathfinding_settings().avoid_sharp ||
           mon.get_pathfinding_settings().avoid_traps;
}

std::vector<material_id> ccb::domains::creatures::get_absorb_material( const monster &mon )
{
    return mon.type->absorb_material;
}

std::vector<material_id> ccb::domains::creatures::get_no_absorb_material( const monster &mon )
{
    return mon.type->no_absorb_material;
}


bool monster::is_underwater() const
{
    return underwater && can_submerge();
}

bool monster::is_on_ground() const
{
    // TODO: actually make this work
    return false;
}

bool monster::has_weapon() const
{
    return has_flag( mon_flag_WIELDED_WEAPON ) && !has_effect( effect_disarmed ) &&
           !has_effect( effect_maimed_arm ); // monsters can actually have weapons, silly
}

bool monster::is_warm() const
{
    return has_flag( mon_flag_WARM );
}

bool monster::in_species( const species_id &spec ) const
{
    return type->in_species( spec );
}

bool monster::is_elec_immune() const
{
    return is_immune_damage( damage_electric );
}

bool monster::is_immune_effect( const efftype_id &effect ) const
{
    // Data-defined immunity must be honored before legacy effect-specific
    // branches return their material/species result.
    for( const flag_id &flag : effect->immune_flags ) {
        if( has_flag( flag ) ) {
            return true;
        }
    }

    if( effect == effect_onfire ) {
        return is_immune_damage( damage_heat ) ||
               made_of( phase_id::LIQUID ) ||
               has_flag( mon_flag_FIREY );
    }

    if( effect == effect_bleed ) {
        return ( type->bloodType() == fd_null || type->bleed_rate == 0 );
    }

    if( effect == effect_venom_dmg ||
        effect == effect_venom_player1 ||
        effect == effect_venom_player2 ) {
        return ( !made_of( material_flesh ) && !made_of( material_iflesh ) ) ||
               type->in_species( species_NETHER ) || type->in_species( species_MIGO ) ||
               type->in_species( species_LEECH_PLANT );
    }

    if( effect == effect_paralyzepoison ||
        effect == effect_badpoison ||
        effect == effect_venom_weaken ||
        effect == effect_poison ) {
        return type->in_species( species_ZOMBIE ) || type->in_species( species_NETHER ) ||
               type->in_species( species_MIGO ) ||
               !made_of_any( Creature::cmat_flesh ) || type->in_species( species_LEECH_PLANT );
    }

    if( effect == effect_tpollen ) {
        return type->in_species( species_PLANT );
    }

    if( effect == effect_stunned ) {
        return has_flag( mon_flag_STUN_IMMUNE );
    }

    if( effect == effect_downed ) {
        if( type->bodytype == "insect" || type->bodytype == "flying insect" || type->bodytype == "spider" ||
            type->bodytype == "crab" ) {
            return ccb::sim::random::ratio( world(),  3, 4 );
        } else {
            return type->bodytype == "snake" || type->bodytype == "blob" || type->bodytype == "fish" ||
                   has_flag( mon_flag_IMMOBILE ) || has_flag( json_flag_CANNOT_MOVE );
        }
    }
    return false;
}

bool monster::check_immunity_data( const field_immunity_data &ft ) const
{
    for( const flag_id &flag : ft.immunity_data_flags ) {
        if( has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

bool monster::is_immune_damage( const damage_type_id &dt ) const
{
    if( !dt->mon_immune_flags.empty() ) {
        for( const std::string &mf : dt->mon_immune_flags ) {
            if( has_flag( mon_flag_id( mf ) ) ) {
                return true;
            }
        }
    }
    // FIXME: Hardcoded damage type specific immunities
    if( dt == damage_heat && ( made_of( material_steel ) || made_of( material_stone ) ) ) {
        return true;
    }
    if( dt == damage_electric && type->sp_defense == &mdefense::zapback ) {
        return true;
    }

    return false;
}


float monster::fall_damage_mod() const
{
    if( flies() ) {
        return 0.0f;
    }

    switch( type->size ) {
        case creature_size::tiny:
            return 0.2f;
        case creature_size::small:
            return 0.6f;
        case creature_size::medium:
            return 1.0f;
        case creature_size::large:
            return 1.4f;
        case creature_size::huge:
            return 2.0f;
        case creature_size::num_sizes:
            debugmsg( "ERROR: Invalid Creature size class." );
            return 0.0f;
    }

    return 0.0f;
}

int monster::impact( const int force, const tripoint_bub_ms &p )
{
    if( force <= 0 ) {
        return force;
    }

    const float mod = fall_damage_mod();
    int total_dealt = 0;
    if( target_map( *this ).has_flag( ter_furn_flag::TFLAG_SHARP, p ) ) {
        const int cut_damage = std::max( 0.0f, 10 * mod - get_armor_type( damage_cut,
                                         bodypart_id( "torso" ) ) );
        apply_damage( nullptr, bodypart_id( "torso" ), cut_damage );
        total_dealt += 10 * mod;
    }

    const int bash_damage = std::max( 0.0f, force * mod - get_armor_type( damage_bash,
                                      bodypart_id( "torso" ) ) );
    apply_damage( nullptr, bodypart_id( "torso" ), bash_damage );
    total_dealt += force * mod;

    add_effect( effect_downed, time_duration::from_turns( ccb::sim::random::range( world(),  0,
                mod * 3 + 1 ) ) );

    return total_dealt;
}

bool monster::is_hallucination() const
{
    return hallucination;
}

bool monster::is_electrical() const
{
    return in_species( species_ROBOT ) || has_flag( mon_flag_ELECTRIC ) ||
           in_species( species_CYBORG ) || has_effect( effect_absorbed_electric );
}

bool monster::is_fae() const
{
    return has_flag( mon_flag_FAE_CREATURE );
}

bool monster::is_nether() const
{
    return in_species( species_HORROR ) || in_species( species_NETHER ) ||
           in_species( species_nether_player_hate );
}

// The logic is If PSI_NULL, no -> If HAS_MIND, yes -> if ZOMBIE, no -> if HUMAN, yes -> else, no, and monsters temporarily immune to telepathy cannot be seen
bool monster::has_mind() const
{
    return ( ( !in_species( species_PSI_NULL ) && has_flag( mon_flag_HAS_MIND ) ) ||
             ( !in_species( species_PSI_NULL ) && !in_species( species_ZOMBIE ) &&
               has_flag( mon_flag_HUMAN ) ) ) &&
           !has_effect( effect_eff_monster_immune_to_telepathy );
}

field_type_id monster::bloodType() const
{
    if( is_hallucination() ) {
        return fd_null;
    }
    return type->bloodType();
}
field_type_id monster::gibType() const
{
    if( is_hallucination() ) {
        return fd_null;
    }
    return type->gibType();
}

creature_size monster::get_size() const
{
    return static_cast<creature_size>( type->size + size_bonus );
}

units::mass monster::get_weight() const
{
    return enchantment_cache->modify_value( enchant_vals::mod::TOTAL_WEIGHT,
                                            units::operator*( type->weight, get_size() / type->size ) );
}

units::mass monster::weight_capacity() const
{
    return get_weight() * type->mountable_weight_ratio;
}

units::volume monster::get_volume() const
{
    return units::operator*( type->volume, get_size() / type->size );
}

bool monster::is_dead() const
{
    return dead || is_dead_state();
}

bool monster::is_nemesis() const
{
    return has_flag( mon_flag_NEMESIS );
}

float monster::power_rating() const
{
    // This should probably be replaced by something based on difficulty,
    // at least for smarter critters using it for evaluation.
    float ret = get_size() - 2.0f; // Zed gets 1, cat -1, hulk 3
    ret += is_ranged_attacker() ? 2.0f : 0.0f;
    // Hostile stuff gets a big boost
    // Neutral moose will still get burned if it comes close
    return ret;
}

float monster::speed_rating() const
{
    float ret = get_speed() / 100.0f;
    const auto leap = type->special_attacks.find( "leap" );
    if( leap != type->special_attacks.end() ) {
        // TODO: Make this calculate sane values here
        ret += 0.5f;
    }

    return ret;
}

int monster::get_hp_max( const bodypart_id & ) const
{
    return type->hp;
}

int monster::get_hp_max() const
{
    return type->hp;
}

int monster::get_hp( const bodypart_id & ) const
{
    return hp;
}

int monster::get_hp() const
{
    return hp;
}

float ccb::domains::creatures::get_mountable_weight_ratio( const monster &mon )
{
    return mon.type->mountable_weight_ratio;
}

const pathfinding_settings &monster::get_pathfinding_settings() const
{
    return type->path_settings;
}

std::function<bool( const tripoint_bub_ms & )> monster::get_path_avoid() const
{
    return [this]( const tripoint_bub_ms & p ) {
        map &here = target_map( *this );
        // If we can't move there and can't bash it, don't path through it.
        if( !can_move_to( p ) && ( !type->bash_skill.empty() ||
                                   !ccb::domains::maps::is_bashable( here,  p ) ) ) {
            return true;
        }

        // Avoid nearby creatures if we have the flag.
        int radius;
        if( has_flag( mon_flag_PRIORITIZE_TARGETS ) ) {
            radius = 2;
        } else if( has_flag( mon_flag_PATH_AVOID_DANGER ) ) {
            radius = 1;
        } else {
            return false;
        }
        const ccb::sim::WorldRuntime *const rt = world();
        if( rl_dist( p, pos_bub() ) <= radius && rt != nullptr && rt->creatures() != nullptr &&
            rt->creatures()->creature_at( p ) ) {
            return true;
        }
        return false;
    };
}

static void add_item_overlay_id( const item &item,
                                 std::vector<std::pair<std::string, std::string>> &overlay_ids,
                                 const std::vector<std::string> &suffixes,
                                 std::vector<std::optional<color_grading_mask>> *masks )
{
    const std::string overlay_id = "worn_" + item.typeId().str();
    for( const std::string &suffix : suffixes ) {
        std::string full_id = overlay_id;
        full_id += "_";
        full_id += suffix;
        overlay_ids.emplace_back( std::move( full_id ), "" );
        if( masks ) {
            masks->push_back( item.get_color_grading_mask() );
        }
    }
}

static void add_generic_overlay_id( const std::string &base_id,
                                    std::vector<std::pair<std::string, std::string>> &overlay_ids,
                                    const std::vector<std::string> &suffixes )
{
    for( const std::string &suffix : suffixes ) {
        std::string full_id = base_id;
        full_id += "_";
        full_id += suffix;
        overlay_ids.emplace_back( std::move( full_id ), "" );
    }
}

std::vector<std::pair<std::string, std::string>> monster::get_overlay_ids(
            std::vector<std::optional<color_grading_mask>> *masks ) const
{
    std::vector<std::pair<std::string, std::string>> rval;

    // get effects
    // at this moment we share id for effect overlay for character and for monster
    if( show_creature_overlay_icons ) {
        // if at one point there would be more overlay types than one
        // someone would need to tinker pre-allocation
        rval.reserve( effects->size() );
        for( const auto &eff_pr : *effects ) {
            rval.emplace_back( "effect_" + eff_pr.first.str(), "" );
        }
    }

    std::vector<std::string> overlay_suffixes;
    if( !type->bodytype.empty() ) {
        overlay_suffixes.emplace_back( type->bodytype );
    }
    const std::string mon_id = type->id.str();
    if( !mon_id.empty() ) {
        overlay_suffixes.emplace_back( mon_id );
    }

    if( masks ) {
        masks->assign( rval.size(), std::nullopt );
    }
    if( armor_item ) {
        add_item_overlay_id( *armor_item, rval, overlay_suffixes, masks );
    }
    if( tack_item ) {
        add_generic_overlay_id( "worn_tack", rval, overlay_suffixes );
        if( masks ) {
            masks->resize( rval.size(), tack_item->get_color_grading_mask() );
        }
    }
    if( storage_item ) {
        add_generic_overlay_id( "worn_storage", rval, overlay_suffixes );
        if( masks ) {
            masks->resize( rval.size(), storage_item->get_color_grading_mask() );
        }
    }
    for( const auto &[slot, equipment] : custom_pet_equipment ) {
        if( equipment ) {
            add_item_overlay_id( *equipment, rval, overlay_suffixes, masks );
        }
    }

    return rval;
}
