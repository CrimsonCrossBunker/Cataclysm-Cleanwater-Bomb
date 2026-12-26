#include "domains/systems/profession.h"
#include "domains/systems/profession_internal.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <map>
#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic.h"
#include "domains/missions/mission.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/character/pimpl.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "item.h"

static const json_character_flag json_flag_NO_CBM_INSTALLATION( "NO_CBM_INSTALLATION" );
static const trait_group::Trait_group_tag
Trait_group_BG_survival_story_UNIVERSAL( "BG_survival_story_UNIVERSAL" );
static const trait_id trait_NO_CBM_INSTALLATION( "NO_CBM_INSTALLATION" );

struct bionic_data;

namespace
{
generic_factory<profession> all_profs( "profession" );
} // namespace

generic_factory<profession> &ccb::domains::registries::profession_registry()
{
    return all_profs;
}

/** @relates string_id */
template<>
const profession &string_id<profession>::obj() const
{
    return all_profs.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<profession>::is_valid() const
{
    return all_profs.is_valid( *this );
}

struct ccb::domains::registries::profession_blacklist_state {
    profession_blacklist blacklist;
};

namespace
{
profession_blacklist &prof_blacklist()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::profession_blacklist_state>().blacklist;
}
} // namespace

void profession_blacklist::load_profession_blacklist( const JsonObject &jo,
        std::string_view src )
{
    prof_blacklist().load( jo, src );
}

void profession_blacklist::load( const JsonObject &jo, std::string_view )
{
    if( !professions.empty() ) {
        DebugLog( D_INFO, DC_ALL ) << "Loading profession black with one already loaded, resetting";
        profession_blacklist::reset();
    }

    const std::string type = jo.get_string( "subtype" );

    if( type == "whitelist" ) {
        whitelist = true;
    } else if( type == "blacklist" ) {
        whitelist = false;
    } else {
        jo.throw_error( "Invalid subtype %s for profession blacklist" );
    }

    mandatory( jo, false, "professions", professions );
}

void profession_blacklist::check_consistency() const
{
    for( const string_id<profession> &p : professions ) {
        if( !p.is_valid() ) {
            debugmsg( "Invalid profession %s in blacklist", p.str() );
        }
    }
}

void ccb::domains::registries::insert_platform_profession_blacklist(
    const PlatformBlacklistData &value )
{
    auto &blacklist = prof_blacklist();
    blacklist.whitelist = value.whitelist;
    for( const std::string &entry : value.entries ) {
        blacklist.professions.emplace( entry );
    }
}

void ccb::domains::registries::erase_platform_profession_blacklist(
    const PlatformBlacklistData &value )
{
    auto &blacklist = prof_blacklist();
    for( const std::string &entry : value.entries ) {
        blacklist.professions.erase( string_id<profession>( entry ) );
    }
}

void profession_blacklist::reset()
{
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::profession_blacklist_state>() ) {
        state->blacklist.professions.clear();
        state->blacklist.whitelist = false;
    }
}

bool profession::is_blacklisted() const
{
    const auto &blacklist = prof_blacklist();
    if( blacklist.whitelist ) {
        return blacklist.professions.count( id ) == 0;
    }
    return blacklist.professions.count( id ) != 0;
}

profession::profession()
    : _name_male( no_translation( "null" ) ),
      _name_female( no_translation( "null" ) ),
      _description_male( no_translation( "null" ) ),
      _description_female( no_translation( "null" ) )

{
}

void profession::load_profession( const JsonObject &jo, const std::string &src )
{
    all_profs.load( jo, src );
}

void profession::finalize_all()
{
    all_profs.finalize();
}

namespace
{
class skilllevel_reader : public generic_typed_reader<skilllevel_reader>
{
    public:
        std::pair<skill_id, int> get_next( JsonValue &jv ) const {
            JsonObject jo = jv.get_object();
            return std::pair<skill_id, int>( skill_id( jo.get_string( "name" ) ), jo.get_int( "level" ) );
        }
        template<typename C>
        void erase_next( std::string &&id_str, C &container ) const {
            const skill_id id = skill_id( std::move( id_str ) );
            reader_detail::handler<C>().erase_if( container, [&id]( const std::pair<skill_id, int> &e ) {
                return e.first == id;
            } );
        }
};
} // namespace

namespace
{
class addiction_reader : public generic_typed_reader<addiction_reader>
{
    public:
        addiction get_next( JsonValue &jv ) const {
            JsonObject jo = jv.get_object();
            return addiction( addiction_id( jo.get_string( "type" ) ), jo.get_int( "intensity" ) );
        }
        template<typename C>
        void erase_next( std::string &&type_str, C &container ) const {
            const addiction_id type( type_str );
            reader_detail::handler<C>().erase_if( container, [&type]( const addiction & e ) {
                return e.type == type;
            } );
        }
};

class item_reader : public generic_typed_reader<item_reader>
{
    public:
        profession::itypedec get_next( JsonValue &jv ) const {
            // either a plain item type id string, or an array with item type id
            // and as second entry the item description.
            if( jv.test_string() ) {
                return profession::itypedec( jv.get_string() );
            }
            JsonArray jarr = jv.get_array();
            const std::string id = jarr.get_string( 0 );
            const snippet_id snippet( jarr.get_string( 1 ) );
            return profession::itypedec( id, snippet );
        }
        template<typename C>
        void erase_next( std::string &&id, C &container ) const {
            reader_detail::handler<C>().erase_if( container, [&id]( const profession::itypedec & e ) {
                return e.type_id.str() == id;
            } );
        }
};
void load_profession_names( const JsonObject &jo, bool was_loaded,
                            translation &male_out, translation &female_out )
{
    // If the "name" is an object then we have to deal with gender-specific titles.
    if( jo.has_object( "name" ) ) {
        JsonObject name_obj = jo.get_object( "name" );
        // Specifying translation context here to avoid adding unnecessary json code for every profession
        // NOLINTNEXTLINE(cata-json-translation-input)
        male_out = to_translation( "profession_male", name_obj.get_string( "male" ) );
        // NOLINTNEXTLINE(cata-json-translation-input)
        female_out = to_translation( "profession_female", name_obj.get_string( "female" ) );
    } else if( jo.has_string( "name" ) ) {
        // Same profession names for male and female in English.
        // Still need different names in other languages.
        const std::string name = jo.get_string( "name" );
        female_out = to_translation( "profession_female", name );
        male_out = to_translation( "profession_male", name );
    } else if( !was_loaded ) {
        jo.throw_error( "missing mandatory member \"name\"" );
    }
}

void load_profession_descriptions( const JsonObject &jo, bool was_loaded,
                                   translation &male_out, translation &female_out )
{
    if( was_loaded && !jo.has_member( "description" ) ) {
        return;
    }
    std::string desc_male;
    std::string desc_female;
    bool use_default_description = true;
    if( jo.has_object( "description" ) ) {
        JsonObject desc_obj = jo.get_object( "description" );
        desc_obj.allow_omitted_members();
        if( desc_obj.has_member( "male" ) && desc_obj.has_member( "female" ) ) {
            use_default_description = false;
            mandatory( desc_obj, false, "male", desc_male, text_style_check_reader() );
            mandatory( desc_obj, false, "female", desc_female, text_style_check_reader() );
        }
    }
    if( use_default_description ) {
        std::string desc;
        mandatory( jo, false, "description", desc, text_style_check_reader() );
        desc_male = desc;
        desc_female = desc;
    }
    // These also may differ depending on the language settings!
    male_out = to_translation( "prof_desc_male", desc_male );
    female_out = to_translation( "prof_desc_female", desc_female );
}

template<typename LegacyVec, typename GroupId>
void load_profession_items_slot( const JsonObject &items_obj, bool was_loaded,
                                 const char *slot_name, const std::string &ctx,
                                 LegacyVec &legacy_out, GroupId &group_out )
{
    if( items_obj.has_array( slot_name ) ) {
        optional( items_obj, was_loaded, slot_name, legacy_out, item_reader {} );
    }
    if( items_obj.has_object( slot_name ) ) {
        group_out = item_group::load_item_group(
                        items_obj.get_member( slot_name ), "collection", ctx );
    }
}
} // namespace

void profession::load( const JsonObject &jo, std::string_view )
{
    load_profession_names( jo, was_loaded, _name_male, _name_female );
    load_profession_descriptions( jo, was_loaded, _description_male, _description_female );
    std::string background_group_id;
    optional( jo, was_loaded, "npc_background", _starting_npc_background,
              Trait_group_BG_survival_story_UNIVERSAL );
    optional( jo, was_loaded, "chargen_allow_npc", _chargen_allow_npc, true );
    optional( jo, was_loaded, "age_lower", age_lower, DEFAULT_PROF_AGE_LOWER );
    optional( jo, was_loaded, "age_upper", age_upper, DEFAULT_PROF_AGE_UPPER );
    optional( jo, was_loaded, "starting_cash", _starting_cash );

    if( jo.has_string( "vehicle" ) ) {
        _starting_vehicle = vproto_id( jo.get_string( "vehicle" ) );
    }
    if( jo.has_array( "pets" ) ) {
        for( JsonObject subobj : jo.get_array( "pets" ) ) {
            int count = subobj.get_int( "amount" );
            mtype_id mon = mtype_id( subobj.get_string( "name" ) );
            for( int start = 0; start < count; ++start ) {
                _starting_pets.push_back( mon );
            }
        }
    }

    if( jo.has_array( "spells" ) ) {
        for( JsonObject subobj : jo.get_array( "spells" ) ) {
            int level = subobj.get_int( "level" );
            spell_id sp = spell_id( subobj.get_string( "id" ) );
            _starting_spells.emplace( sp, level );
        }
    }

    mandatory( jo, was_loaded, "points", _point_cost );

    if( !was_loaded || jo.has_member( "items" ) ) {
        const std::string c = "items for profession " + id.str();
        JsonObject items_obj = jo.get_object( "items" );
        load_profession_items_slot( items_obj, was_loaded, "both", c,
                                    legacy_starting_items, _starting_items );
        load_profession_items_slot( items_obj, was_loaded, "male", c,
                                    legacy_starting_items_male, _starting_items_male );
        load_profession_items_slot( items_obj, was_loaded, "female", c,
                                    legacy_starting_items_female, _starting_items_female );
    }
    optional( jo, was_loaded, "no_bonus", no_bonus );

    if( jo.has_member( "requirement" ) ) {
        _requirements.clear();
        if( jo.has_string( "requirement" ) ) {
            _requirements.emplace_back( jo.get_string( "requirement" ) );
        } else if( jo.has_array( "requirement" ) ) {
            mandatory( jo, was_loaded, "requirement", _requirements );
        } else {
            jo.throw_error_at( "requirement", "requirement must be string or array" );
        }
    }

    optional( jo, was_loaded, "hard_requirement", hard_requirement, false );

    if( hard_requirement && _requirements.empty() ) {
        jo.throw_error_at( "hard_requirement",
                           "Cannot have hard requirement when object has no requirements" );
    }

    optional( jo, was_loaded, "skills", _starting_skills, skilllevel_reader {} );
    optional( jo, was_loaded, "addictions", _starting_addictions, addiction_reader {} );
    // TODO: use string_id<bionic_type> or so
    optional( jo, was_loaded, "CBMs", _starting_CBMs, string_id_reader<::bionic_data> {} );
    optional( jo, was_loaded, "proficiencies", _starting_proficiencies );
    optional( jo, was_loaded, "recipes", _starting_recipes );
    // TODO: use string_id<mutation_branch> or so
    optional( jo, was_loaded, "traits", _starting_traits );
    optional( jo, was_loaded, "forbidden_traits", _forbidden_traits,
              string_id_reader<::mutation_branch> {} );
    optional( jo, was_loaded, "flags", flags, auto_flags_reader<> {} );

    optional( jo, was_loaded, "hobbies", _hobby_exclusion );
    optional( jo, was_loaded, "whitelist_hobbies", hobbies_whitelist, true );

    optional( jo, was_loaded, "starting_styles", _starting_martialarts );
    optional( jo, was_loaded, "starting_styles_choices", _starting_martialarts_choices );
    optional( jo, was_loaded, "starting_styles_choices_amount", ma_choice_amount, 1 );

    // Flag which denotes if a profession is a hobby
    optional( jo, was_loaded, "subtype", _subtype, "" );
    optional( jo, was_loaded, "missions", _missions, string_id_reader<::mission_type> {} );
}

const profession *profession::generic()
{
    const string_id<profession> generic_profession_id(
        options_manager::get_option<std::string>( DynamicDataLoader::get_instance().options(),
                "GENERIC_PROFESSION_ID" ) );
    return &generic_profession_id.obj();
}

const std::vector<profession> &profession::get_all()
{
    return all_profs.get_all();
}

std::vector<string_id<profession>> profession::get_all_hobbies()
{
    std::vector<profession> all = profession::get_all();
    std::vector<profession_id> ret;

    // remove all non-hobbies from list of professions
    const auto new_end = std::remove_if( all.begin(),
    all.end(), [&]( const profession & arg ) {
        return !arg.is_hobby();
    } );
    all.erase( new_end, all.end() );

    // convert to string_id's then return
    for( const profession &p : all ) {
        ret.emplace( ret.end(), p.ident() );
    }
    return ret;
}

void profession::reset()
{
    all_profs.reset();
    profession_detail::reset_item_substitutions();
}

void profession::check_definitions()
{
    profession_detail::check_item_substitutions_consistency();
    for( const profession &prof : all_profs.get_all() ) {
        prof.check_definition();
    }
    prof_blacklist().check_consistency();
}

void profession::check_item_definitions( const itypedecvec &items ) const
{
    for( const profession::itypedec &itd : items ) {
        if( !item::type_is_defined( itd.type_id ) ) {
            debugmsg( "profession %s: item %s does not exist", id.str(), itd.type_id.str() );
        } else if( !itd.snip_id.is_null() ) {
            const itype *type = item::find_type( itd.type_id );
            if( type->snippet_category.empty() ) {
                debugmsg( "profession %s: item %s has no snippet category - no description can "
                          "be set", id.str(), itd.type_id.str() );
            } else {
                if( !itd.snip_id.is_valid() ) {
                    debugmsg( "profession %s: there's no snippet with id %s",
                              id.str(), itd.snip_id.str() );
                }
            }
        }
    }
}

void profession::check_definition() const
{
    check_item_definitions( legacy_starting_items );
    check_item_definitions( legacy_starting_items_female );
    check_item_definitions( legacy_starting_items_male );
    if( !no_bonus.is_empty() && !item::type_is_defined( no_bonus ) ) {
        debugmsg( "no_bonus item '%s' is not an itype_id", no_bonus.c_str() );
    }

    if( !item_group::group_is_defined( _starting_items ) ) {
        debugmsg( "_starting_items group is undefined" );
    }
    if( !item_group::group_is_defined( _starting_items_male ) ) {
        debugmsg( "_starting_items_male group is undefined" );
    }
    if( !item_group::group_is_defined( _starting_items_female ) ) {
        debugmsg( "_starting_items_female group is undefined" );
    }
    if( _starting_vehicle && !_starting_vehicle.is_valid() ) {
        debugmsg( "vehicle prototype %s for profession %s does not exist", _starting_vehicle.c_str(),
                  id.c_str() );
    }
    for( const auto &a : _starting_CBMs ) {
        if( !a.is_valid() ) {
            debugmsg( "bionic %s for profession %s does not exist", a.c_str(), id.c_str() );
        }
    }
    if( !_starting_CBMs.empty() && !is_hobby() ) {
        bool has_interface = false;
        for( const trait_and_var &t : _starting_traits ) {
            if( t.trait.is_valid() ) {
                // Accept traits that cancel NO_CBM_INSTALLATION (e.g. CBM_Interface)
                const std::vector<trait_id> &t_cancels = t.trait->cancels;
                if( std::find( t_cancels.begin(), t_cancels.end(),
                               trait_NO_CBM_INSTALLATION ) != t_cancels.end() ) {
                    has_interface = true;
                    break;
                }
                // Accept traits that have the NO_CBM_INSTALLATION flag themselves:
                // the profession pre-installs CBMs but blocks future installation.
                if( t.trait->flags.count( json_flag_NO_CBM_INSTALLATION ) ) {
                    has_interface = true;
                    break;
                }
            }
        }
        if( !has_interface ) {
            debugmsg( "profession %s has starting CBMs but no trait that cancels "
                      "NO_CBM_INSTALLATION (e.g. CBM_Interface)", id.c_str() );
        }
    }

    for( const proficiency_id &pid : _starting_proficiencies ) {
        if( !pid.is_valid() ) {
            debugmsg( "proficiency %s for profession %s does not exist", pid.str(), id.str() );
        }
    }

    for( const trait_and_var &t : _starting_traits ) {
        if( !t.trait.is_valid() ) {
            debugmsg( "trait %s for profession %s does not exist", t.trait.str(), id.str() );
        }
    }
    for( const auto &elem : _starting_pets ) {
        if( !elem.is_valid() ) {
            debugmsg( "starting pet %s for profession %s does not exist", elem.c_str(), id.c_str() );
        }
    }
    for( const string_id<profession> &hobby : _hobby_exclusion ) {
        if( !hobby.is_valid() ) {
            debugmsg( "hobby %s for profession %s does not exist", hobby.str(), id.str() );
        } else if( !hobby->is_hobby() ) {
            debugmsg( "hobby %s for profession %s is a profession", hobby.str(), id.str() );
        }
    }
    for( const auto &elem : _starting_skills ) {
        if( !elem.first.is_valid() ) {
            debugmsg( "skill %s for profession %s does not exist", elem.first.c_str(), id.c_str() );
        }
    }

    for( const auto &m : _missions ) {
        if( !m.is_valid() ) {
            debugmsg( "starting mission %s for profession %s does not exist", m.c_str(), id.c_str() );
        }

        if( std::find( m->origins.begin(), m->origins.end(), ORIGIN_GAME_START ) == m->origins.end() ) {
            debugmsg( "starting mission %s for profession %s must include an origin of ORIGIN_GAME_START",
                      m.c_str(), id.c_str() );
        }
    }
}

bool profession::has_initialized()
{
    const DynamicDataLoader &loader = DynamicDataLoader::get_instance();
    if( !loader.is_data_finalized() || loader.options() == nullptr ) {
        return false;
    }
    const string_id<profession> generic_profession_id(
        options_manager::get_option<std::string>( loader.options(), "GENERIC_PROFESSION_ID" ) );
    return generic_profession_id.is_valid();
}
