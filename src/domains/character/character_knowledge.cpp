#include "domains/character/character.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_martial_arts.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/character/martialarts.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/character/player_control.h"

static const bionic_id bio_memory( "bio_memory" );

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_transition_contacts( "transition_contacts" );

static const flag_id json_flag_FIX_FARSIGHT( "FIX_FARSIGHT" );

static const itype_id itype_cookbook_human( "cookbook_human" );

static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const json_character_flag json_flag_PRED2( "PRED2" );
static const json_character_flag json_flag_PRED3( "PRED3" );
static const json_character_flag json_flag_PRED4( "PRED4" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_READ_IN_DARKNESS( "READ_IN_DARKNESS" );

static const skill_id skill_speech( "speech" );

static const trait_id trait_CANNIBAL( "CANNIBAL" );
static const trait_id trait_HATES_BOOKS( "HATES_BOOKS" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_LOVES_BOOKS( "LOVES_BOOKS" );
static const trait_id trait_PROF_DICEMASTER( "PROF_DICEMASTER" );
static const trait_id trait_SAPIOVORE( "SAPIOVORE" );
static const trait_id trait_SPIRITUAL( "SPIRITUAL" );

std::vector<matype_id> ccb::domains::character::known_styles( const Character &char_self,
        bool teachable_only )
{
    return char_self.progression().martial_arts_data->get_known_styles( teachable_only );
}

bool Character::has_identified( const itype_id &item_id ) const
{
    return inventory_.items_identified.count( item_id ) > 0;
}

void Character::identify( const item &item )
{
    if( has_identified( item.typeId() ) ) {
        return;
    }
    if( !ccb::domains::items::is_identifiable( item ) ) {
        debugmsg( "tried to identify non-book item" );
        return;
    }

    const ::item &book = item; // alias
    cata_assert( !has_identified( item.typeId() ) );
    inventory_.items_identified.insert( item.typeId() );
    cata_assert( has_identified( item.typeId() ) );

    const auto &reading = item.type->book;
    const skill_id &skill = reading->skill;

    add_msg_if_player( _( "You skim %s to find out what's in it." ), book.type_name() );
    if( skill && get_skill_level_object( skill ).can_train() ) {
        add_msg_if_player( m_info, _( "Can bring your %s knowledge to %d." ),
                           skill.obj().name(), reading->level );
        if( reading->req != 0 ) {
            add_msg_if_player( m_info, _( "Requires %1$s knowledge level %2$d to understand." ),
                               skill.obj().name(), reading->req );
        }
    }

    if( reading->intel != 0 ) {
        add_msg_if_player( m_info, _( "Requires intelligence of %d to easily read." ), reading->intel );
    }
    //It feels wrong to use a pointer to *this, but I can't find any other player pointers in this method.
    if( ccb::domains::character::book_fun_for( *this,  book, *this ) != 0 ) {
        add_msg_if_player( m_info, _( "Reading this book affects your morale by %d." ),
                           ccb::domains::character::book_fun_for( *this,  book,
                                   *this ) );
    }

    if( book.type->use_methods.count( "MA_MANUAL" ) ) {
        const matype_id style_to_learn = martial_art_learned_from( *book.type );
        add_msg_if_player( m_info, _( "You can learn %s style from it." ), style_to_learn->name );
        add_msg_if_player( m_info, _( "This fighting style is %s to learn." ),
                           martialart_difficulty( style_to_learn ) );
        add_msg_if_player( m_info, _( "It would be easier to master if you'd have skill expertise in %s." ),
                           style_to_learn->primary_skill->name() );
        add_msg_if_player( m_info, _( "A training session with this book takes %s." ),
                           to_string_clipped( world(), reading->time ) );
    } else {
        add_msg_if_player( m_info, _( "A chapter of this book takes %s to read." ),
                           to_string_clipped( world(), reading->time ) );
    }

    std::vector<std::string> crafting_recipes;
    std::vector<std::string> practice_recipes;
    for( const islot_book::recipe_with_description_t &elem : reading->recipes ) {
        // If the player knows it, they recognize it even if it's not clearly stated.
        if( elem.is_hidden() && !knows_recipe( elem.recipe ) ) {
            continue;
        }
        if( elem.recipe->is_practice() ) {
            practice_recipes.emplace_back( elem.recipe->result_name( false, world() ) );
        } else {
            crafting_recipes.emplace_back( elem.name( world() ) );
        }
    }
    if( !crafting_recipes.empty() ) {
        add_msg_if_player( m_info, string_format( _( "This book can help you craft: %s" ),
                           enumerate_as_string( crafting_recipes ) ) );
    }
    if( !practice_recipes.empty() ) {
        add_msg_if_player( m_info, string_format( _( "This book can help you practice: %s" ),
                           enumerate_as_string( practice_recipes ) ) );
    }
    const std::size_t num_total_recipes = crafting_recipes.size() + practice_recipes.size();
    if( num_total_recipes < reading->recipes.size() ) {
        add_msg_if_player( m_info, _( "It might help you figuring out some more recipes." ) );
    }
}

void ccb::domains::character::clear_identified( Character &char_self )
{
    char_self.inventory_state().items_identified.clear();
}

bool Character::has_martialart( const matype_id &m ) const
{
    return progression_.martial_arts_data->has_martialart( m );
}

void ccb::domains::character::handle_skill_warning( Character &char_self,  const skill_id &id,
        bool force_warning )
{
    // Reminder frequency must not alter the authoritative gameplay RNG.
    if( ( char_self.world() != nullptr &&
          char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
              char_self ) : char_self.has_native_player_control() ) &&
        ( force_warning || rng_visual( 1, 5 ) == 1 ) ) {
        SkillLevel &level = char_self.get_skill_level_object( id );

        const Skill &skill = id.obj();
        std::string skill_name = skill.name();
        int curLevel = level.level();

        char_self.add_msg_if_player( m_info, _( "This task is too simple to train your %s beyond %d." ),
                                     skill_name, curLevel );
    }
}

std::vector<skill_id> ccb::domains::character::skills_offered_to( const Character &char_self,
        const Character *you )
{
    std::vector<skill_id> ret;
    for( const auto &pair : *char_self.progression()._skills ) {
        const skill_id &id = pair.first;
        if( id->is_teachable() && pair.second.level() > 0 &&
            ( !you || you->get_knowledge_level( id ) < pair.second.level() ) ) {
            ret.push_back( id );
        }
    }
    return ret;
}

std::vector<matype_id> ccb::domains::character::styles_offered_to( const Character &char_self,
        const Character *you )
{
    if( you ) {
        return you->progression().martial_arts_data->get_unknown_styles(
                   *char_self.progression().martial_arts_data, true );
    }
    return char_self.progression().martial_arts_data->get_known_styles( true );
}

std::vector<spell_id> ccb::domains::character::spells_offered_to( const Character &char_self,
        const Character *you )
{
    std::vector<spell_id> teachable;
    for( const spell_id &sp : char_self.progression().magic->spells() ) {
        const spell &teacher_spell = char_self.progression().magic->get_spell( sp );
        if( sp->teachable && ( !you || you->progression().magic->can_learn_spell( *you, sp ) ) ) {
            if( you && you->progression().magic->knows_spell( sp ) ) {
                const spell &student_spell = you->progression().magic->get_spell( sp );
                if( student_spell.is_max_level( *you ) ||
                    student_spell.get_level( you->world() ) >= teacher_spell.get_level( char_self.world() ) ) {
                    continue;
                }
            }
            teachable.emplace_back( sp );
        }
    }
    return teachable;
}

void ccb::domains::character::zero_all_skills( Character &char_self )
{
    ccb::domains::character::set_all_skills( char_self,  0 );
}

void ccb::domains::character::set_all_skills( Character &char_self,  const int lvl )
{
    for( Skill &skill : Skill::skills ) {
        char_self.set_skill_level( skill.ident(), lvl );
    }
}

SkillLevelMap ccb::domains::character::get_all_skills( const Character &char_self )
{
    SkillLevelMap skills = *char_self.progression()._skills;
    for( std::pair<const skill_id, SkillLevel> &sk : skills ) {
        sk.second.level( std::round( char_self.enchantment_cache->modify_value( sk.first,
                                     sk.second.level() ) ) );
    }
    return skills;
}

const SkillLevel &Character::get_skill_level_object( const skill_id &ident ) const
{
    return progression_._skills->get_skill_level_object( ident );
}

SkillLevel &Character::get_skill_level_object( const skill_id &ident )
{
    return progression_._skills->get_skill_level_object( ident );
}

float Character::get_skill_level( const skill_id &ident ) const
{
    return enchantment_cache->modify_value( ident,
                                            progression_._skills->get_skill_level( ident ) + progression_._skills->get_progress_level(
                                                    ident ) );
}

float Character::get_skill_level( const skill_id &ident, const item &context ) const
{
    return enchantment_cache->modify_value( ident, progression_._skills->get_skill_level( ident,
                                            context ) + progression_._skills->get_progress_level( ident,
                                                    context ) );
}

int Character::get_knowledge_level( const skill_id &ident ) const
{
    return progression_._skills->get_knowledge_level( ident );
}

float ccb::domains::character::get_knowledge_plus_progress( const Character &char_self,
        const skill_id &ident )
{
    return char_self.progression()._skills->get_knowledge_level( ident ) +
           char_self.progression()._skills->get_knowledge_progress_level( ident );
}

int Character::get_knowledge_level( const skill_id &ident, const item &context ) const
{
    return progression_._skills->get_knowledge_level( ident, context );
}

float ccb::domains::character::get_average_skill_level( const Character &char_self,
        const skill_id &ident )
{
    return ( char_self.get_skill_level( ident ) + ccb::domains::character::get_knowledge_plus_progress(
                 char_self,  ident ) ) / 2;
}

float ccb::domains::character::get_greater_skill_or_knowledge_level( const Character &char_self,
        const skill_id &ident )
{
    return char_self.get_skill_level( ident ) > ccb::domains::character::get_knowledge_plus_progress(
               char_self,  ident ) ? char_self.get_skill_level(
               ident ) : ccb::domains::character::get_knowledge_plus_progress( char_self,  ident );
}

void Character::set_skill_level( const skill_id &ident, const int level )
{
    get_skill_level_object( ident ).level( level );
}

void ccb::domains::character::mod_skill_level( Character &char_self,  const skill_id &ident,
        const int delta )
{
    char_self.progression()._skills->mod_skill_level( ident, delta );
}
void Character::set_knowledge_level( const skill_id &ident, const int level )
{
    get_skill_level_object( ident ).knowledgeLevel( level );
}

void ccb::domains::character::mod_knowledge_level( Character &char_self,  const skill_id &ident,
        const int delta )
{
    char_self.progression()._skills->mod_knowledge_level( ident, delta );
}

int ccb::domains::character::read_speed( const Character &char_self )
{
    // Stat window shows stat effects on based on current stat
    const float intel = 2.0f + char_self.get_int() / 8.0f;
    // 4 int = 72 seconds, 8 int = 60 seconds, 12 int = 51 seconds, 16 int = 45 seconds, 20 int = 40 seconds
    /** @EFFECT_INT affects reading speed by an decreasing amount the higher intelligence goes, intially about 9% per point at 4 int to lower than 4% at 20+ int */
    time_duration ret = 180_seconds / intel;

    ret = char_self.enchantment_cache->modify_value( enchant_vals::mod::READING_SPEED_MULTIPLIER, ret );
    if( ret < 1_seconds ) {
        ret = 1_seconds;
    }
    return ret * 100 / 1_minutes;
}

bool Character::meets_skill_requirements( const std::map<skill_id, int> &req,
        const item &context ) const
{
    return progression_._skills->meets_skill_requirements( req, context );
}

bool Character::meets_skill_requirements( const construction &con ) const
{
    return std::all_of( con.required_skills.begin(), con.required_skills.end(),
    [&]( const std::pair<skill_id, int> &pr ) {
        return get_knowledge_level( pr.first ) >= pr.second;
    } );
}

void ccb::domains::character::do_skill_rust( Character &char_self )
{
    for( std::pair<const skill_id, SkillLevel> &pair : *char_self.progression()._skills ) {
        const Skill &aSkill = *pair.first;
        SkillLevel &skill_level_obj = pair.second;

        if( aSkill.is_combat_skill() &&
            ( ( char_self.has_flag( json_flag_PRED2 ) && calendar::once_every( char_self.world(), 8_hours ) ) ||
              ( char_self.has_flag( json_flag_PRED3 ) && calendar::once_every( char_self.world(), 4_hours ) ) ||
              ( char_self.has_flag( json_flag_PRED4 ) &&
                calendar::once_every( char_self.world(), 3_hours ) ) ) ) {
            // Their brain is optimized to remember this
            if( ccb::sim::random::chance( char_self.world(),  13 ) ) {
                // They've already passed the roll to avoid rust at
                // this point, but print a message about it now and
                // then.
                //
                // 13 combat skills.
                // This means PRED2/PRED3/PRED4 think of hunting on
                // average every 8/4/3 hours, enough for immersion
                // without becoming an annoyance.
                //
                char_self.add_msg_if_player( _( "Your heart races as you recall your most recent hunt." ) );
                char_self.mod_stim( 1 );
            }
            continue;
        }

        const int rust_resist = char_self.enchantment_cache->get_value_add(
                                    enchant_vals::mod::SKILL_RUST_RESIST );
        const float rust_resist_mult = 1.0f + char_self.enchantment_cache->get_value_multiply(
                                           enchant_vals::mod::SKILL_RUST_RESIST );
        if( skill_level_obj.rust( calendar::now( char_self.world() ), rust_resist, rust_resist_mult ) ) {
            ccb::domains::character::mod_power_level( char_self,  -bio_memory->power_trigger );
        }
    }
}

static std::optional<mtype_id> monster_type_of( const Creature *c )
{
    return c ? c->monster_type_id() : std::nullopt;
}

bool ccb::domains::character::knows_creature_type( const Character &char_self,  const Creature *c )
{
    if( const std::optional<mtype_id> type_id = monster_type_of( c ) ) {
        return ccb::domains::character::knows_creature_type( char_self, *type_id );
    }
    return false;
}

bool ccb::domains::character::knows_creature_type( const Character &char_self,  const mtype_id &c )
{
    return char_self.progression().known_monsters.count( c ) > 0;
}

void ccb::domains::character::set_knows_creature_type( Character &char_self,  const Creature *c )
{
    if( const std::optional<mtype_id> type_id = monster_type_of( c ) ) {
        ccb::domains::character::set_knows_creature_type( char_self, *type_id );
    }
}

void ccb::domains::character::set_knows_creature_type( Character &char_self,  const mtype_id &c )
{
    char_self.progression().known_monsters.emplace( c );
}

bool ccb::domains::character::knows_trap( const Character &char_self,  const tripoint_bub_ms &pos )
{
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const tripoint_abs_ms p = ccb::domains::maps::get_abs( here, pos );
    return char_self.progression().known_traps.count( p ) > 0;
}

void ccb::domains::character::add_known_trap( Character &char_self,  const tripoint_bub_ms &pos,
        const trap &t )
{
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const tripoint_abs_ms p = ccb::domains::maps::get_abs( here, pos );
    if( t.is_null() ) {
        char_self.progression().known_traps.erase( p );
    } else {
        // TODO: known_traps should map to a trap_str_id
        char_self.progression().known_traps[p] = t.id.str();
    }
}

int ccb::domains::character::persuade_skill( const Character &char_self )
{
    /** @EFFECT_INT slightly increases talking skill */
    /** @EFFECT_PER slightly increases talking skill */
    /** @EFFECT_SPEECH increases talking skill */
    float ret = char_self.get_int() + char_self.get_per() + char_self.get_skill_level(
                    skill_speech ) * 3;
    ret = char_self.enchantment_cache->modify_value( enchant_vals::mod::SOCIAL_PERSUADE, ret );
    return round( ret );
}

int ccb::domains::character::lie_skill( const Character &char_self )
{
    /** @EFFECT_INT slightly increases talking skill */
    /** @EFFECT_PER slightly increases talking skill */
    /** @EFFECT_SPEECH increases talking skill */
    float ret = char_self.get_int() + char_self.get_per() + char_self.get_skill_level(
                    skill_speech ) * 3;
    ret = char_self.enchantment_cache->modify_value( enchant_vals::mod::SOCIAL_LIE, ret );
    return round( ret );
}

book_mastery ccb::domains::character::get_book_mastery( const Character &char_self,
        const item &book )
{
    if( !book.is_book() || !char_self.has_identified( book.typeId() ) ) {
        return book_mastery::CANT_DETERMINE;
    }
    // TODO: add illiterate check?

    const cata::value_ptr<islot_book> &type = book.type->book;
    const skill_id &skill = type->skill;

    if( !skill ) {
        // book gives no skill
        return book_mastery::MASTERED;
    }

    const int skill_level = char_self.get_knowledge_level( skill );
    const int skill_requirement = type->req;
    const int max_skill_learnable = type->level;

    if( skill_requirement > skill_level ) {
        return book_mastery::CANT_UNDERSTAND;
    }
    if( skill_level >= max_skill_learnable ) {
        return book_mastery::MASTERED;
    }
    return book_mastery::LEARNING;
}

bool ccb::domains::character::fun_to_read( const Character &char_self,  const item &book )
{
    return ccb::domains::character::book_fun_for( char_self,  book, char_self ) > 0;
}

int ccb::domains::character::book_fun_for( const Character & /*char_self*/, const item &book,
        const Character &p )
{
    int fun_bonus = book.type->book->fun;
    if( !book.is_book() ) {
        debugmsg( "called avatar::book_fun_for with non-book" );
        return 0;
    }

    // If you don't have a problem with eating humans, To Serve Man becomes rewarding
    if( ( p.has_trait( trait_CANNIBAL ) || p.has_flag( json_flag_PSYCHOPATH ) ||
          p.has_trait( trait_SAPIOVORE ) ) &&
        book.typeId() == itype_cookbook_human ) {
        fun_bonus = std::abs( fun_bonus );
    } else if( p.has_trait( trait_SPIRITUAL ) && book.has_flag( flag_INSPIRATIONAL ) ) {
        fun_bonus = std::abs( fun_bonus * 3 );
    }

    if( p.has_trait( trait_LOVES_BOOKS ) ) {
        fun_bonus++;
    } else if( p.has_trait( trait_HATES_BOOKS ) ) {
        if( book.type->book->fun > 0 ) {
            fun_bonus = 0;
        } else {
            fun_bonus--;
        }
    }

    if( fun_bonus > 1 && ccb::domains::items::get_chapters( book ) > 0 &&
        ccb::domains::items::get_remaining_chapters( book,  p ) == 0 ) {
        fun_bonus /= 2;
    }

    return fun_bonus;
}

read_condition_result ccb::domains::character::check_read_condition( const Character &char_self,
        const item &book )
{
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    read_condition_result result = read_condition_result::SUCCESS;
    if( !book.is_book() ) {
        result |= read_condition_result::NOT_BOOK;
    } else {
        const optional_vpart_position vp = ccb::domains::maps::veh_at( here, char_self.pos_bub() );
        if( vp && vp->vehicle().player_in_control( here, char_self ) ) {
            result |= read_condition_result::DRIVING;
        }

        if( !ccb::domains::character::fun_to_read( char_self,  book ) &&
            !ccb::domains::character::has_morale_to_read( char_self ) &&
            char_self.has_identified( book.typeId() ) ) {
            result |= read_condition_result::MORALE_LOW;
        }

        const book_mastery mastery = ccb::domains::character::get_book_mastery( char_self,  book );
        if( mastery == book_mastery::CANT_UNDERSTAND ) {
            result |= read_condition_result::CANT_UNDERSTAND;
        }
        if( mastery == book_mastery::MASTERED ) {
            result |= read_condition_result::MASTERED;
        }

        const bool book_requires_intelligence = book.type->book->intel > 0;
        if( book_requires_intelligence && char_self.has_trait( trait_ILLITERATE ) ) {
            result |= read_condition_result::ILLITERATE;
        }
        if( char_self.has_flag( json_flag_HYPEROPIC ) &&
            !char_self.worn_with_flag( json_flag_FIX_FARSIGHT ) &&
            !char_self.has_effect( effect_contacts ) &&
            !char_self.has_effect( effect_transition_contacts ) &&
            !char_self.has_flag( json_flag_ENHANCED_VISION ) ) {
            result |= read_condition_result::NEED_GLASSES;
        }
        if( char_self.fine_detail_vision_mod() > 4 && !book.has_flag( flag_CAN_USE_IN_DARK ) ) {
            result |= read_condition_result::TOO_DARK;
        }
        if( char_self.is_blind() ) {
            result |= read_condition_result::BLIND;
        }
    }
    return result;
}

const Character *ccb::domains::character::get_book_reader( const Character &char_self,
        const item &book,
        std::vector<std::string> &reasons )
{
    const ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const bool player_reader = ( wr->controls() != nullptr ? wr->controls()->controlled( char_self ) :
                                 char_self.has_native_player_control() );

    const Character *reader = nullptr;

    if( !book.is_book() ) {
        reasons.push_back( player_reader ? string_format(
                               _( "Your %s is not good reading material." ),
                               book.tname() ) :
                           string_format( _( "The %s is not good reading material." ), book.tname() )
                         );
        return nullptr;
    }

    const cata::value_ptr<islot_book> &type = book.type->book;
    const skill_id &book_skill = type->skill;
    const int book_skill_requirement = type->req;

    // Check for conditions that immediately disqualify the player from reading:
    read_condition_result condition = ccb::domains::character::check_read_condition( char_self,  book );
    if( condition & read_condition_result::DRIVING ) {
        reasons.emplace_back( _( "It's a bad idea to read while driving!" ) );
        return nullptr;
    }
    if( condition & read_condition_result::MORALE_LOW ) {
        // Low morale still permits skimming
        reasons.emplace_back( player_reader ?
                              _( "What's the point of studying?  (Your morale is too low!)" )  :
                              string_format( _( "What's the point of studying?  (%s's morale is too low!)" ),
                                             char_self.disp_name() ) );
        return nullptr;
    }
    if( condition & read_condition_result::CANT_UNDERSTAND ) {
        reasons.push_back( player_reader ? string_format(
                               _( "%s %d needed to understand.  You have %d" ),
                               book_skill->name(), book_skill_requirement, char_self.get_knowledge_level( book_skill ) ) :
                           string_format( _( "%s %d needed to understand.  %s has %d" ), book_skill->name(),
                                          book_skill_requirement, char_self.disp_name(), char_self.get_knowledge_level( book_skill ) ) );
        return nullptr;
    }

    // Check for conditions that disqualify us only if no other Characters can read to us
    if( condition & read_condition_result::ILLITERATE ) {
        reasons.emplace_back( player_reader ? _( "You can't make sense of the text." ) :
                              string_format(
                                  _( "%s can't make sense of the text." ), char_self.disp_name() ) );
    } else if( condition & read_condition_result::NEED_GLASSES ) {
        reasons.emplace_back( player_reader ? _( "Your eyes won't focus without reading glasses." )
                              :
                              string_format( _( "%s's eyes won't focus without reading glasses." ), char_self.disp_name() ) );
    } else if( condition & read_condition_result::TOO_DARK &&
               !char_self.has_flag( json_flag_READ_IN_DARKNESS ) && !book.has_flag( flag_CAN_USE_IN_DARK ) ) {
        // Too dark to read only applies if the player can read to himself
        reasons.emplace_back( _( "It's too dark to read!" ) );
        return nullptr;
    } else {
        return ( &char_self );
    }

    if( ! player_reader ) {
        // NPCs are too proud to ask for help, perhaps someday they will not be
        return nullptr;
    }

    //Check for other Characters to read for you, negates Illiterate and Far Sighted
    //The fastest-reading Character is chosen
    if( char_self.is_deaf() ) {
        reasons.emplace_back( _( "Maybe someone could read that to you, but you're deaf!" ) );
        return nullptr;
    }

    time_duration time_taken = time_duration::from_turns( INT_MAX );
    std::vector<Character *> candidates = ccb::domains::character::get_crafting_helpers( char_self );

    for( const Character *elem : candidates ) {
        // Check for disqualifying factors:
        condition = ccb::domains::character::check_read_condition( *( elem ),  book );
        if( condition & read_condition_result::ILLITERATE ) {
            reasons.push_back( string_format( _( "%s can't make sense of the text." ),
                                              elem->disp_name() ) );
        } else if( condition & read_condition_result::CANT_UNDERSTAND ) {
            reasons.push_back( string_format( _( "%s %d needed to understand.  %s has %d" ),
                                              book_skill->name(), book_skill_requirement, elem->disp_name(),
                                              elem->get_knowledge_level( book_skill ) ) );
        } else if( condition & read_condition_result::NEED_GLASSES ) {
            reasons.push_back( string_format( _( "%s needs reading glasses!" ),
                                              elem->disp_name() ) );
        } else if( condition & read_condition_result::TOO_DARK ) {
            reasons.push_back( string_format(
                                   _( "It's too dark for %s to read!" ),
                                   elem->disp_name() ) );
        } else if( !elem->sees( here, char_self ) ) {
            reasons.push_back( string_format( _( "%s could read that to you, but they can't see you." ),
                                              elem->disp_name() ) );
        } else if( condition & read_condition_result::MORALE_LOW ) {
            // Low morale still permits skimming
            reasons.push_back( string_format( _( "%s morale is too low!" ), elem->disp_name( true ) ) );
        } else if( condition & read_condition_result::BLIND ) {
            reasons.push_back( string_format( _( "%s is blind." ), elem->disp_name() ) );
        } else {
            time_duration proj_time = ccb::domains::character::time_to_read( char_self,  book, *elem );
            if( proj_time < time_taken ) {
                reader = elem;
                time_taken = proj_time;
            }
        }
    }
    //end for all candidates
    return reader;
}

time_duration ccb::domains::character::time_to_read( const Character &char_self,  const item &book,
        const Character &reader,
        const Character *learner )
{
    const auto &type = book.type->book;
    const skill_id &skill = type->skill;
    // The reader's reading speed has an effect only if they're trying to understand the book as they read it
    // Reading speed is assumed to be how well you learn from books (as opposed to hands-on experience)
    const bool try_understand = ccb::domains::character::fun_to_read( reader,  book ) ||
                                reader.get_knowledge_level( skill ) < type->level;
    int reading_speed = try_understand ? std::max( ccb::domains::character::read_speed( reader ),
                        ccb::domains::character::read_speed( char_self ) ) : ccb::domains::character::read_speed(
                            char_self );
    if( learner ) {
        reading_speed = std::max( reading_speed, ccb::domains::character::read_speed( *( learner ) ) );
    }

    time_duration retval = type->time * reading_speed / 100;
    const bool ignore_light = book.has_flag( flag_CAN_USE_IN_DARK );
    retval *= std::min( char_self.fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ),
                        reader.fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ) );

    const int effective_int = std::min( { char_self.get_int(), reader.get_int(), learner ? learner->get_int() : INT_MAX } );
    if( type->intel > effective_int && !reader.has_trait( trait_PROF_DICEMASTER ) ) {
        retval += type->time * ( time_duration::from_seconds( type->intel - effective_int ) / 1_minutes );
    }
    if( !char_self.has_identified( book.typeId() ) ) {
        //skimming
        retval /= 10;
    }
    return retval;
}
