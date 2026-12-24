#include "item_sub_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

using namespace ccb::internal::item_sub_split;

namespace
{
struct CanCraftRecipeCache {
    std::unordered_map<const recipe *, bool> entries;
    time_point valid_turn = calendar::turn_zero;
    uint64_t valid_reservation_generation = 0;
};
} // namespace

static bool can_craft_recipe( const recipe *r, const temp_crafting_inventory &crafting_inv,
                              const time_point &now, const Character *crafter )
{
    ccb::sim::WorldRuntime *const wr = crafter != nullptr ? crafter->world() : nullptr;
    if( wr == nullptr ) {
        return r->deduped_requirements().can_make_with_inventory(
                   crafter, crafting_inv,
                   r->get_component_filter(), 1, craft_flags::stop_on_failure );
    }
    std::shared_ptr<void> slot = wr->get_or_init_cache_slot(
                                     ccb::sim::WorldDomainSlot::can_craft_cache,
    []() -> std::shared_ptr<void> {
        return std::make_shared<CanCraftRecipeCache>();
    } );
    CanCraftRecipeCache &cache = *static_cast<CanCraftRecipeCache *>( slot.get() );
    const uint64_t reservation_generation = get_craft_reservations( wr ).generation();
    if( cache.valid_turn != now ||
        cache.valid_reservation_generation != reservation_generation ) {
        cache.valid_turn = now;
        cache.valid_reservation_generation = reservation_generation;
        cache.entries.clear();
    }
    if( cache.entries.count( r ) > 0 ) {
        return cache.entries.at( r );
    }
    cache.entries[r] = r->deduped_requirements().can_make_with_inventory(
                           crafter, crafting_inv,
                           r->get_component_filter(), 1, craft_flags::stop_on_failure );
    return cache.entries.at( r );
}

namespace
{

void append_milling_info( const item &item_self, std::vector<iteminfo> &info,
                          const iteminfo_query *parts )
{
    if( !item_self.type->milling_data || item_self.type->milling_data->into_.is_null() ||
        !parts->test( iteminfo_parts::DESCRIPTION_MILLEABLE ) ) {
        return;
    }

    const islot_milling &mdata = *item_self.type->milling_data;
    const recipe rec = *mdata.recipe_;

    if( rec.is_null() ) {
        debugmsg( _( "Failed to find milling recipe for %s." ),
                  item_self.tname( 1, false ) );
        return;
    }

    const int product_size = rec.makes_amount();
    const requirement_data::alter_item_comp_vector &components =
        rec.simple_requirements().get_components();
    int lot_size = 0;

    // Making the assumption that milling only uses a single type of input product. Support for mixed products would require additional logic.
    // We also make the assumption that this is the only relevant input, so if lubricants etc. was to be added more logic would be needed.
    for( const std::vector<item_comp> &component : components ) {
        for( const item_comp &comp : component ) {
            if( comp.type == item_self.typeId() ) {
                lot_size = comp.count;
                break;
            }
        }

        if( lot_size > 0 ) {
            break;
        }
    }

    if( lot_size == 0 ) {
        debugmsg( _( "Failed to find milling recipe for %s. It can't be milled." ),
                  item_self.display_name().c_str() );
    } else {
        std::string rate_info = string_format(
                                    _( "* <neutral>%d %s</neutral> can be turned into <neutral>%d %s</neutral>." ),
                                    lot_size,
                                    item_self.type->nname( lot_size ), product_size,
                                    mdata.into_->nname( product_size ) );

        info.emplace_back( "DESCRIPTION",
                           string_format( _( "* This item can be <info>milled</info>." ) ) );
        info.emplace_back( "DESCRIPTION", rate_info );
    }
}

void append_brew_and_compost_info( const item &item_self, std::vector<iteminfo> &info,
                                   const iteminfo_query *parts )
{
    if( item_self.is_brewable() ) {
        const item &brewed = item_self;
        if( parts->test( iteminfo_parts::DESCRIPTION_BREWABLE_DURATION ) ) {
            const time_duration btime = ccb::domains::items::brewing_time( brewed );
            int btime_i = to_days<int>( btime );
            if( btime <= 2_days ) {
                btime_i = to_hours<int>( btime );
                info.emplace_back( "DESCRIPTION",
                                   string_format( n_gettext( "* Once set in a vat, this "
                                                  "will ferment in around %d hour.",
                                                  "* Once set in a vat, this will ferment in "
                                                  "around %d hours.", btime_i ), btime_i ) );
            } else {
                info.emplace_back( "DESCRIPTION",
                                   string_format( n_gettext( "* Once set in a vat, this "
                                                  "will ferment in around %d day.",
                                                  "* Once set in a vat, this will ferment in "
                                                  "around %d days.", btime_i ), btime_i ) );
            }
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_BREWABLE_PRODUCTS ) ) {
            for( const std::pair<const std::pair<itype_id, std::string>, int> &res :
                 ccb::domains::items::brewing_results( brewed ) ) {
                info.emplace_back( "DESCRIPTION",
                                   string_format( _( "* Fermenting this will produce "
                                                     "<neutral>%s</neutral>." ),
                                                  res.first.first->nname( res.second ) ) );
            }
        }
    }

    if( item_self.is_compostable() ) {
        const item &composted = item_self;
        if( parts->test( iteminfo_parts::DESCRIPTION_COMPOSTABLE_DURATION ) ) {
            const time_duration btime = ccb::domains::items::composting_time( composted );
            int btime_i = to_days<int>( btime );
            if( btime <= 2_days ) {
                btime_i = to_hours<int>( btime );
                info.emplace_back( "DESCRIPTION",
                                   string_format( n_gettext( "* Once set in an anaerobic digester, this "
                                                  "will ferment in around %d hour.",
                                                  "* Once set in an anaerobic digester, this will ferment in "
                                                  "around %d hours.", btime_i ), btime_i ) );
            } else {
                info.emplace_back( "DESCRIPTION",
                                   string_format( n_gettext( "* Once set in an anaerobic digester, this "
                                                  "will ferment in around %d day.",
                                                  "* Once set in an anaerobic digester, this will ferment in "
                                                  "around %d days.", btime_i ), btime_i ) );
            }
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_COMPOSTABLE_PRODUCTS ) ) {
            for( const std::pair<const std::pair<itype_id, std::string>, int> &res :
                 ccb::domains::items::composting_results( composted ) ) {
                info.emplace_back( "DESCRIPTION",
                                   string_format( _( "* Fermenting this will produce "
                                                     "<neutral>%s</neutral>." ),
                                                  res.first.first->nname( res.second ) ) );
            }
        }
    }
}

void append_armor_container_info( const item &item_self, std::vector<iteminfo> &info,
                                  const iteminfo_query *parts, const Character &player_character )
{
    // Does the item fit into any armor?
    std::vector<std::reference_wrapper<const item>> armor_containers;
    auto /*std::vector<item>::const_iterator*/ [begin, end] =
        item_controller->get_armor_containers( item_self.volume() );
    for( std::vector<item>::const_iterator iter = begin; iter != end; ++iter ) {
        if( ccb::domains::items::can_contain_directly( *iter, item_self ).success() ) {
            armor_containers.emplace_back( *iter );
        }
    }

    if( !armor_containers.empty() && parts->test( iteminfo_parts::DESCRIPTION_ARMOR_CONTAINERS ) ) {
        insert_separation_line( info );
        const bool too_many_items = armor_containers.size() > 100;
        std::vector<std::string> armor_containers_str;
        for( const item &it : armor_containers ) {
            // This sorts the green worn items in front of others, as '<' sorts before 'a', 'B' etc.
            if( player_character.is_wearing( it.type->get_id() ) ) {
                armor_containers_str.emplace_back( string_format( "<good>%s</good>", it.type->nname( 1 ) ) );
            } else if( !too_many_items ) {
                armor_containers_str.emplace_back( it.type->nname( 1 ) );
            }
        }
        const int unworn_items = armor_containers.size() - armor_containers_str.size();
        if( too_many_items && armor_containers_str.empty() ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "<bold>Can be stored in %d unworn wearables.</bold>" ), unworn_items ) );
        } else if( too_many_items && unworn_items > 0 ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "<bold>Can be stored in (worn)</bold>: %s.  And %d unworn wearables." ),
                                              enumerate_lcsorted_with_limit( armor_containers_str, 30 ), unworn_items ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "<bold>Can be stored in (wearables)</bold>: %s." ),
                                              enumerate_lcsorted_with_limit( armor_containers_str, 30 ) ) );
        }
    }
}

void append_transform_and_notes_info( const item &item_self, std::vector<iteminfo> &info,
                                      const iteminfo_query *parts, const time_point &now )
{
    if( parts->test( iteminfo_parts::DESCRIPTION_ACTIVATABLE_TRANSFORMATION ) ) {
        insert_separation_line( info );
        for( const auto &u : item_self.type->use_methods ) {
            const std::optional<int> time_to_do =
                u.second.get_actor_ptr() ?
                u.second.get_actor_ptr()->delayed_transform_turns_remaining( item_self, now ) :
                std::nullopt;
            if( !time_to_do ) {
                continue;
            }
            if( *time_to_do <= 0 ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "It's done and <info>can be activated</info>." ) );
            } else {
                const std::string time = to_string_clipped(
                                             item_self.runtime_state().world,
                                             time_duration::from_turns( *time_to_do ) );
                info.emplace_back( "DESCRIPTION",
                                   string_format( _( "It will be done in %s." ),
                                                  time.c_str() ) );
            }
        }
    }

    auto const item_note = item_self.tags_state().item_vars.find( "item_note" );

    if( item_note != item_self.tags_state().item_vars.end() &&
        parts->test( iteminfo_parts::DESCRIPTION_NOTES ) ) {
        insert_separation_line( info );
        std::string ntext;
        auto const item_note_tool = item_self.tags_state().item_vars.find( "item_note_tool" );
        const use_function *use_func =
            item_note_tool != item_self.tags_state().item_vars.end() ?
            item_controller->find_template(
                itype_id( item_note_tool->second.str() ) )->get_use( "inscribe" ) :
            nullptr;
        const std::optional<std::string> gerund =
            ( use_func && use_func->get_actor_ptr() ) ?
            use_func->get_actor_ptr()->inscription_gerund() : std::nullopt;
        if( gerund ) {
            //~ %1$s: gerund (e.g. carved), %2$s: item name, %3$s: inscription text
            ntext = string_format( pgettext( "carving", "%1$s on the %2$s is: %3$s" ),
                                   *gerund, item_self.tname(), item_note->second.str() );
        } else {
            //~ %1$s: inscription text
            ntext = string_format( pgettext( "carving", "Note: %1$s" ), item_note->second.str() );
        }
        info.emplace_back( "DESCRIPTION", ntext );
    }
}

void append_recipes_and_vparts_info( const item &item_self, std::vector<iteminfo> &info,
                                     const iteminfo_query *parts, Character &player_character )
{
    // Recipes using this item as an ingredient
    if( parts->test( iteminfo_parts::DESCRIPTION_APPLICABLE_RECIPES ) ) {
        // with the inventory display allowing you to select items, showing the things you could make with contained items could be confusing.
        const itype_id &tid = item_self.typeId();
        const temp_crafting_inventory &crafting_inv = player_character.crafting_inventory();
        const recipe_subset &available_recipe_subset = ccb::domains::character::get_group_available_recipes(
                    player_character );
        const std::set<const recipe *> &item_recipes = available_recipe_subset.of_component( tid );

        insert_separation_line( info );
        if( item_recipes.empty() ) {
            info.emplace_back( "DESCRIPTION", _( "You know of nothing you could craft with it." ) );
        } else {
            std::vector<std::string> crafts;
            scoped_provider_quality_cache qualities( player_character.crafting_inventory() );
            crafts.reserve( item_recipes.size() );
            for( const recipe *r : item_recipes ) {
                const bool can_make = can_craft_recipe( r, crafting_inv,
                                                        calendar::now( player_character.world() ),
                                                        &player_character );
                // Endarken recipes that can't be crafted with the survivor's inventory
                const std::string name = r->result_name( /* decorated = */ true,
                                         player_character.world() );
                crafts.emplace_back( can_make ? name : string_format( "<dark>%s</dark>", name ) );
            }
            const std::string recipes = enumerate_lcsorted_with_limit( crafts, 15 );
            info.emplace_back( " DESCRIPTION", string_format( _( "You could use it to craft: %s" ), recipes ) );
        }
    }

    if( item_self.is_armor() ) {
        const ret_val<void> can_wear = player_character.can_wear( item_self, true );
        if( !can_wear.success() ) {
            insert_separation_line( info );
            // can_wear returns a translated string
            info.emplace_back( "DESCRIPTION", string_format( "<bad>%s</bad>", can_wear.str() ) );
        }
    }

    // Vehicle parts or appliances using this item as a component
    if( parts->test( iteminfo_parts::DESCRIPTION_VEHICLE_PARTS ) ) {
        const itype_id tid = item_self.typeId();
        std::vector<vpart_info> vparts;

        for( const vpart_info &vpi : vehicles::parts::get_all() ) {
            if( vpi.base_item == tid ) {
                vparts.push_back( vpi );
            }
        }

        const auto print_parts = [&info, &player_character](
                                     const std::vector<vpart_info> &vparts_list,
                                     std::string_view install_where,
                                     const std::function<bool( const vpart_info & )> &predicate
        ) {
            std::vector<std::string> result_parts;
            for( const vpart_info &vp : vparts_list ) {
                const bool is_duplicate = std::any_of( result_parts.begin(), result_parts.end(),
                [name = vp.name()]( const std::string & r ) {
                    return r == name;
                } );

                if( is_duplicate || !predicate( vp ) ) {
                    continue; // skip part variants, they have same part names
                }

                const bool can_install = player_character.meets_skill_requirements( vp.install_skills );
                const std::string name = vp.name();

                // Endarken parts that can't be installed with the character's skills
                result_parts.emplace_back( can_install ? name : string_format( "<dark>%s</dark>", name ) );
            }

            if( result_parts.empty() ) {
                return;
            }

            const std::string installable_parts = enumerate_lcsorted_with_limit( result_parts, 15 );

            insert_separation_line( info );
            info.emplace_back( " DESCRIPTION", string_format( install_where, installable_parts ) );
        };

        print_parts( vparts, _( "You could install it in a vehicle: %s" ),
        []( const vpart_info & vp ) {
            return !vp.has_flag( vpart_bitflags::VPFLAG_APPLIANCE ) &&
                   !vp.has_flag( "NO_INSTALL_HIDDEN" ) &&
                   !vp.has_flag( "NO_INSTALL_PLAYER" );
        } );

        print_parts( vparts, _( "You could install it as an appliance: %s" ),
        []( const vpart_info & vp ) {
            return vp.has_flag( vpart_bitflags::VPFLAG_APPLIANCE );
        } );
    }
}

} // namespace

void ccb::domains::items::final_info( const item &item_self, std::vector<iteminfo> &info,
                                      const iteminfo_query *parts, int batch, bool /* debug */,
                                      const ccb::sim::WorldRuntime *world )
{
    if( item_self.is_null() || world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }

    Character &player_character = world->u();

    if( item_self.has_flag( flag_LEAK_DAM ) && item_self.has_flag( flag_RADIOACTIVE ) &&
        item_self.damage() > 0
        && parts->test( iteminfo_parts::DESCRIPTION_RADIOACTIVITY_DAMAGED ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* The casing of this item has <neutral>cracked</neutral>, "
                              "revealing an <info>ominous green glow</info>." ) );
    }

    if( item_self.has_flag( flag_LEAK_ALWAYS ) && item_self.has_flag( flag_RADIOACTIVE ) &&
        parts->test( iteminfo_parts::DESCRIPTION_RADIOACTIVITY_ALWAYS ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This object is <neutral>surrounded</neutral> by a "
                              "<info>sickly green glow</info>." ) );
    }

    append_milling_info( item_self, info, parts );
    append_brew_and_compost_info( item_self, info, parts );

    if( parts->test( iteminfo_parts::DESCRIPTION_FAULTS ) ) {
        for( const fault_id &e : item_self.faults ) {
            //~ %1$s is the name of a fault and %2$s is the description of the fault
            info.emplace_back( "DESCRIPTION", string_format( _( "* <%3$s>%1$s</%3$s>.  %2$s" ),
                               e.obj().name(), ccb::domains::items::get_fault_description( item_self, e ), e.obj().color() ) );
        }
    }

    append_armor_container_info( item_self, info, parts, player_character );
    append_transform_and_notes_info( item_self, info, parts,
                                     calendar::now( player_character.world() ) );

    // Price and barter value
    const int price_preapoc = ccb::domains::items::price( item_self, false ) * batch;
    const int price_postapoc = ccb::domains::items::price( item_self, true ) * batch;
    if( parts->test( iteminfo_parts::BASE_PRICE ) ) {
        insert_separation_line( info );
        info.emplace_back( "BASE", _( "Price: " ), _( "$<num>" ),
                           iteminfo::is_decimal | iteminfo::no_newline,
                           static_cast<double>( price_preapoc ) / 100 );
    }
    if( parts->test( iteminfo_parts::BASE_BARTER ) ) {
        const std::string space = "  ";
        info.emplace_back( "BASE", space + _( "Barter value: " ), _( "$<num>" ),
                           iteminfo::is_decimal,
                           static_cast<double>( price_postapoc ) / 100 );
    }

    append_recipes_and_vparts_info( item_self, info, parts, player_character );
}

