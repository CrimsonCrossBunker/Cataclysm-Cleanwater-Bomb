#include "domains/iuse/iuse.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <optional>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"
#include "item_core_internal.h"
#include "sim/world/opaque_sync.h"

static const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );
static const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );
static const material_id material_bean( "bean" );
static const material_id material_blood( "blood" );
static const material_id material_bone( "bone" );
static const material_id material_bread( "bread" );
static const material_id material_cheese( "cheese" );
static const material_id material_dried_vegetable( "dried_vegetable" );
static const material_id material_egg( "egg" );
static const material_id material_flesh( "flesh" );
static const material_id material_fruit( "fruit" );
static const material_id material_garlic( "garlic" );
static const material_id material_hblood( "hblood" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_honey( "honey" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_junk( "junk" );
static const material_id material_milk( "milk" );
static const material_id material_mushroom( "mushroom" );
static const material_id material_nut( "nut" );
static const material_id material_tomato( "tomato" );
static const material_id material_veggy( "veggy" );
static const material_id material_wheat( "wheat" );
static const material_id material_wool( "wool" );
static const quality_id qual_GUN( "GUN" );

namespace
{

using repair_tools_by_material_map = std::unordered_map<material_id, std::vector<itype_id>>;

repair_tools_by_material_map build_repair_tools_by_material(
    const std::set<itype_id> &repair_tools,
    const std::set<std::string> &repair_actions )
{
    repair_tools_by_material_map by_mat;
    for( const itype_id &tool : repair_tools ) {
        const auto tmpl_opt = ccb::internal::item_core_split::find_template_list_const( tool );
        if( !tmpl_opt.has_value() ) {
            continue;
        }
        const itype &tool_type = tmpl_opt->get();
        for( const std::string &act : repair_actions ) {
            const use_function *const func = tool_type.get_use( act );
            const std::set<material_id> *const opts =
                ( func != nullptr && func->get_actor_ptr() != nullptr )
                ? func->get_actor_ptr()->repairable_materials()
                : nullptr;
            if( opts == nullptr ) {
                continue;
            }
            for( const material_id &mat : *opts ) {
                std::vector<itype_id> &vec = by_mat[mat];
                if( vec.empty() || vec.back() != tool ) {
                    vec.push_back( tool );
                }
            }
        }
    }
    return by_mat;
}

void populate_itype_repair_tools(
    itype &obj, const repair_tools_by_material_map &repair_by_mat )
{
    if( obj.gun && !obj.has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ) {
        return;
    }
    for( const material_id &mat : obj.repairs_with ) {
        if( const auto it = repair_by_mat.find( mat ); it != repair_by_mat.end() ) {
            obj.repair.insert( it->second.begin(), it->second.end() );
        }
    }
}

} // namespace

void Item_factory::finalize_post( itype &obj )
{
    erase_if( obj.item_tags, [&]( const flag_id & f ) {
        if( !f.is_valid() ) {
            debugmsg( "itype '%s' uses undefined flag '%s'. Please add corresponding 'json_flag' entry to json.",
                      obj.id.str(), f.str() );
            return true;
        }
        return false;
    } );

    obj.hot_flag_bits = 0;
    for( const flag_id &f : obj.item_tags ) {
        obj.hot_flag_bits |= hot_bit_for( f );
    }

    if( obj.gun && !obj.gunmod && !obj.has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ) {
        const quality_id qual_gun_skill( to_upper_case( obj.gun->skill_used.str() ) );
        obj.qualities[qual_GUN].level = std::max( obj.qualities[qual_GUN].level, 1 );
        if( qual_gun_skill.is_valid() ) {
            obj.qualities[qual_gun_skill].level =
                std::max( obj.qualities[qual_gun_skill].level, 1 );
        }
    }

    if( obj.gun && !obj.has_flag( flag_PRIMITIVE_RANGED_WEAPON ) ) {
        std::copy( gun_tools.begin(), gun_tools.end(),
                   std::inserter( obj.repair, obj.repair.begin() ) );
        return;
    }

    if( obj.armor ) {
        finalize_post_armor( obj );
    }

    if( obj.repairs_with.empty() ) {
        for( const auto &mats : obj.materials ) {
            obj.repairs_with.insert( mats.first );
        }
    }

    if( !repair_tools.empty() ) {
        const repair_tools_by_material_map repair_by_mat =
            build_repair_tools_by_material( repair_tools, repair_actions );
        populate_itype_repair_tools( obj, repair_by_mat );
    }

    if( obj.has_flag( json_flag_NO_UNLOAD ) ) {
        for( pocket_data &pocket : obj.pockets ) {
            pocket._no_unload = true;
        }
    }

    if( obj.has_flag( json_flag_NO_RELOAD ) ) {
        for( pocket_data &pocket : obj.pockets ) {
            pocket._no_reload = true;
        }
    }

    for( pocket_data &pocket : obj.pockets ) {
        pocket.name = obj.name;
    }

    if( obj.comestible ) {
        for( const std::pair<const diseasetype_id, float> &elem : obj.comestible->contamination ) {
            const diseasetype_id dtype = elem.first;
            if( !dtype.is_valid() ) {
                debugmsg( "contamination in %s contains invalid diseasetype_id %s.",
                          obj.id.str(), dtype.str() );
            }
        }
    }

    for( const std::tuple<int, int, float, std::string> &fault_groups : obj.fault_groups ) {
        const int weight_override = std::get<0>( fault_groups );
        const fault_group_id fault_g( std::get<3>( fault_groups ) );
        if( weight_override == -1 ) {
            const int weight_add = std::get<1>( fault_groups );
            const float weight_mult = std::get<2>( fault_groups );
            for( const auto &id_and_weight : fault_g.obj().get_weighted_list() ) {
                obj.faults.add_or_replace( id_and_weight.first,
                                           ( id_and_weight.second + weight_add ) * weight_mult );
            }
        } else {
            for( const std::pair<fault_id, int> &id_and_weight : fault_g.obj().get_weighted_list() ) {
                obj.faults.add( id_and_weight.first, weight_override );
            }
        }
    }
}

void Item_factory::finalize()
{
    finalize_item_blacklist();

    // we can no longer add or adjust static item templates
    frozen = true;

    const auto &all_items = item_factory.get_all();
    for( const itype &e : all_items ) {
        finalize_pre( const_cast<itype &>( e ) );
        register_cached_uses( e );
    }
    ccb::internal::item_core_split::pending_material_weight_adjustments().clear();

    const repair_tools_by_material_map repair_by_mat =
        build_repair_tools_by_material( repair_tools, repair_actions );
    std::set<itype_id> saved_repair_tools;
    saved_repair_tools.swap( repair_tools );
    if( all_items.size() >= 16U ) {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( all_items.size() ),
        [&]( const int idx ) {
            itype &item_def = const_cast<itype &>( all_items[static_cast<std::size_t>( idx )] );
            finalize_post( item_def );
            populate_itype_repair_tools( item_def, repair_by_mat );
        } );
        flush_worker_debugmsgs();
    } else {
        for( const itype &e : all_items ) {
            itype &item_def = const_cast<itype &>( e );
            finalize_post( item_def );
            populate_itype_repair_tools( item_def, repair_by_mat );
        }
    }
    repair_tools.swap( saved_repair_tools );

    // We may actually have some runtimes here - ones loaded from saved game
    // TODO: support for runtimes that repair
    for( auto &e : m_runtimes ) {
        finalize_pre( *e.second );
        finalize_post( *e.second );
    }

    // for each item register all (non-obsolete) potential recipes
    for( const std::pair<const recipe_id, recipe> &p : recipe_dict ) {
        const recipe &rec = p.second;
        if( rec.obsolete || rec.will_be_blacklisted() ) {
            continue;
        }
        const itype_id &result = rec.result();
        auto runtime = m_runtimes.find( result );
        if( runtime != m_runtimes.end() ) {
            runtime->second->recipes.push_back( p.first );
        } else {
            auto it = ccb::internal::item_core_split::find_template_list_mod( result );
            if( it.has_value() ) {
                it->get().recipes.push_back( p.first );
            }
        }
    }
}

void Item_factory::set_allergy_flags( itype &item_template )
{
    static const std::array < std::pair < material_id, flag_id>, 29 > all_pairs = { {
            // First allergens:
            // An item is an allergen even if it has trace amounts of allergenic material
            { material_hflesh, flag_ALLERGEN_MEAT },
            { material_iflesh, flag_ALLERGEN_MEAT },
            { material_bread, flag_ALLERGEN_BREAD },
            { material_flesh, flag_ALLERGEN_MEAT },
            { material_cheese, flag_ALLERGEN_CHEESE},
            { material_blood, flag_ALLERGEN_MEAT },
            { material_hblood, flag_ALLERGEN_MEAT },
            { material_bone, flag_ALLERGEN_MEAT },
            { material_wheat, flag_ALLERGEN_WHEAT },
            { material_fruit, flag_ALLERGEN_FRUIT },
            { material_veggy, flag_ALLERGEN_VEGGY },
            { material_dried_vegetable, flag_ALLERGEN_DRIED_VEGETABLE },
            { material_bean, flag_ALLERGEN_VEGGY },
            { material_tomato, flag_ALLERGEN_VEGGY },
            { material_garlic, flag_ALLERGEN_VEGGY },
            { material_nut, flag_ALLERGEN_NUT },
            { material_mushroom, flag_ALLERGEN_VEGGY },
            { material_milk, flag_ALLERGEN_MILK },
            { material_egg, flag_ALLERGEN_EGG },
            { material_junk, flag_ALLERGEN_JUNK },
            // Not food, but we can keep it here
            { material_wool, flag_ALLERGEN_WOOL },
            // Now "made of". Those flags should not be passed
            { material_flesh, flag_CARNIVORE_OK },
            { material_hflesh, flag_CARNIVORE_OK },
            { material_iflesh, flag_CARNIVORE_OK },
            { material_blood, flag_CARNIVORE_OK },
            { material_hblood, flag_CARNIVORE_OK },
            { material_honey, flag_URSINE_HONEY },
            { material_blood, flag_HEMOVORE_FUN },
            { material_hblood, flag_HEMOVORE_FUN }
        }
    };

    const auto &mats = item_template.materials;
    for( const auto &pr : all_pairs ) {
        if( mats.find( pr.first ) != mats.end() ) {
            item_template.item_tags.insert( pr.second );
        }
    }
}

void Item_factory::npc_implied_flags( itype &item_template )
{
    if( item_template.use_methods.count( "explosion" ) > 0 ) {
        item_template.item_tags.insert( flag_DANGEROUS );
    }

    if( item_template.has_flag( flag_DANGEROUS ) ) {
        item_template.item_tags.insert( flag_NPC_THROW_NOW );
    }

    if( item_template.has_flag( flag_BOMB ) ) {
        item_template.item_tags.insert( flag_NPC_ACTIVATE );
    }

    if( item_template.has_flag( flag_NPC_THROW_NOW ) ) {
        item_template.item_tags.insert( flag_NPC_THROWN );
    }

    if( item_template.has_flag( flag_NPC_ACTIVATE ) ||
        item_template.has_flag( flag_NPC_THROWN ) ) {
        item_template.item_tags.insert( flag_NPC_ALT_ATTACK );
    }

    if( item_template.has_flag( flag_DANGEROUS ) ||
        item_template.has_flag( flag_PSEUDO ) || item_template.has_flag( flag_INTEGRATED ) ) {
        item_template.item_tags.insert( flag_TRADER_AVOID );
    }
}

static bool has_pocket_type( const std::vector < pocket_data > &data, pocket_type pk )
{
    for( const pocket_data &pocket : data ) {
        if( pocket.type == pk ) {
            return true;
        }
    }
    return false;
}

static bool has_only_special_pockets( const itype &def )
{
    // There are some places where we need to know whether any non-special
    // pockets have been added.  There might be no pockets, or there might be
    // just the special ones, depending on whether the definition is
    // copied-from another or not.
    if( def.pockets.empty() ) {
        return true;
    }

    const std::vector < pocket_type > special_pockets = { pocket_type::CORPSE, pocket_type::MOD, pocket_type::MIGRATION };

    for( const pocket_data &pocket : def.pockets ) {
        if( std::find( special_pockets.begin(), special_pockets.end(),
                       pocket.type ) == special_pockets.end() ) {
            return false;
        }
    }

    return true;
}

void Item_factory::check_and_create_magazine_pockets( itype &def )
{
    // the item we're trying to migrate must actually have data for ammo
    if( def.magazines.empty() && !( def.magazine || def.tool ) ) {
        return;
    }
    if( def.tool && def.tool->ammo_id.empty() ) {
        // If tool has no ammo type it needs no magazine.
        return;
    }
    if( def.tool && def.tool->max_charges == 0 && def.magazines.empty() ) {
        // If tool has no charges nor magazines, it needs no magazine.
        return;
    }
    if( !has_only_special_pockets( def ) ) {
        // this means pockets were defined in json already
        // we assume they're good to go, or error elsewhere
        if( def.tool && def.tool->max_charges != 0 ) {
            // warn about redundant max_charges definition
            debugmsg( "Redundant max charge value specified for %s with magazine pocket.",
                      def.get_id().str() );
        }
        return;
    }

    // Thing uses no ammo
    if( def.magazine && def.magazine->type.empty() ) {
        return;
    }
    if( def.tool && def.tool->ammo_id.empty() ) {
        return;
    }

    pocket_data mag_data;
    mag_data.holster = true;
    mag_data.raw_volume_capacity = 200_liter;
    mag_data.max_contains_weight = 2000000_kilogram;
    mag_data.max_item_length = 2_km;
    mag_data.watertight = true;
    if( !def.magazines.empty() ) {
        mag_data.type = pocket_type::MAGAZINE_WELL;
        mag_data.rigid = false;
        ammotype default_ammo = ammotype::NULL_ID();
        if( def.tool ) {
            default_ammo = *def.tool->ammo_id.begin();
        }
        if( !default_ammo.is_null() ) {
            auto magazines_for_default_ammo = def.magazines.find( default_ammo );
            if( magazines_for_default_ammo == def.magazines.end() ) {
                debugmsg( "item %s defines magazines but no magazine for its default ammo type",
                          def.get_id().str() );
            } else {
                cata_assert( !magazines_for_default_ammo->second.empty() );
                mag_data.default_magazine = *magazines_for_default_ammo->second.begin();
            }
        }
        for( const std::pair < const ammotype, std::set < itype_id>> &mag_pair : def.magazines ) {
            for( const itype_id &mag_type : mag_pair.second ) {
                mag_data.item_id_restriction.insert( mag_type );
            }
        }
    } else {
        mag_data.type = pocket_type::MAGAZINE;
        mag_data.rigid = true;
        if( def.magazine ) {
            for( const ammotype &amtype : def.magazine->type ) {
                mag_data.ammo_restriction.emplace( amtype, def.magazine->capacity );
            }
        }
        if( def.tool ) {
            for( const ammotype &amtype : def.tool->ammo_id ) {
                mag_data.ammo_restriction.emplace( amtype, def.tool->max_charges );
            }
            def.tool->max_charges = 0;
            def.tool->def_charges = 0;
        }
    }
    def.pockets.push_back( mag_data );
    debugmsg( _( "%s needs pocket definitions" ), def.get_id().str() );
}

void Item_factory::add_special_pockets( itype &def )
{
    if( def.has_flag( flag_CORPSE ) &&
        !has_pocket_type( def.pockets, pocket_type::CORPSE ) ) {
        def.pockets.emplace_back( pocket_type::CORPSE );
    }
    if( ( def.tool || def.gun ) && !has_pocket_type( def.pockets, pocket_type::MOD ) ) {
        pocket_data mod_pocket( pocket_type::MOD );
        mod_pocket.transparent = true;
        def.pockets.emplace_back( mod_pocket );
    }
    if( !has_pocket_type( def.pockets, pocket_type::MIGRATION ) ) {
        def.pockets.emplace_back( pocket_type::MIGRATION );
    }
    if( !has_pocket_type( def.pockets, pocket_type::CABLE ) &&
        def.get_use( "link_up" ) != nullptr ) {
        pocket_data cable_pocket( pocket_type::CABLE );
        cable_pocket.rigid = false;
        def.pockets.emplace_back( cable_pocket );
    }
}
