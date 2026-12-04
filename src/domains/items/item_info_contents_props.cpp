#include "item_sub_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "creature_tracker.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::item_sub_split;

std::vector<std::pair<const item *, int>> get_item_duplicate_counts(
    const std::list<const item *> &items )
{
    std::vector<std::pair<item const *, int>> counted_items;
    for( const item *contents_item : items ) {
        bool found = false;
        for( std::pair<const item *, int> &content : counted_items ) {
            if( ccb::domains::items::display_stacked_with( *(content.first),  *contents_item ) ) {
                content.second += 1;
                found = true;
            }
        }
        if( !found ) {
            std::pair<const item *, int> new_content( contents_item, 1 );
            counted_items.push_back( new_content );
        }
    }
    return counted_items;
}


void ccb::domains::items::contents_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                          bool debug )
{
    ccb::domains::items::contents_info( item_self, info, parts, batch, debug,
                                        g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::contents_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                          bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    if( ( ccb::domains::items::toolmods( item_self ).empty() && ccb::domains::items::gunmods( item_self ).empty() && item_self.get_contents().empty() ) ||
        !parts->test( iteminfo_parts::DESCRIPTION_CONTENTS ) ) {
        return;
    }
    const Character *const viewer = ( world != nullptr && world->primary_avatar() != nullptr )
                                    ? &world->player() : nullptr;
    const std::string space = "  ";

    for( const item *mod : item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self ) ) {
        // mod_str = "(Integrated) Mod: %mod_name% (%mod_location%) "
        std::string mod_str;
        if( ccb::domains::items::is_irremovable( *(mod) ) ) {
            mod_str = _( "Integrated mod: " );
        } else {
            mod_str = _( "Mod: " );
        }
        mod_str += string_format( "<bold>%s</bold>", mod->tname() );
        if( mod->type->gunmod ) {
            mod_str += string_format( " (%s) ", mod->type->gunmod->location.name() );
        }
        insert_separation_line( info );
        info.emplace_back( "DESCRIPTION", mod_str );
        info.emplace_back( "DESCRIPTION", mod->type->description.translated() );
    }

    const std::list<const item *> all_contents = item_self.get_contents().all_items_top();
    const std::vector<std::pair<item const *, int>> counted_contents = get_item_duplicate_counts(
            all_contents );
    bool contents_header = false;
    for( const std::pair<const item *, int> &content_w_count : counted_contents ) {
        const item *contents_item = content_w_count.first;
        int count = content_w_count.second;
        if( !contents_header ) {
            insert_separation_line( info );
            info.emplace_back( "DESCRIPTION", _( "<bold>Contents of this item</bold>:" ) );
            contents_header = true;
        } else {
            // Separate items with a blank line
            info.emplace_back( "DESCRIPTION", space );
        }

        const translation &description = contents_item->type->description;

        if( contents_item->made_of_from_type( phase_id::LIQUID ) ) {
            units::volume contents_volume = contents_item->volume() * batch;
            info.emplace_back( "DESCRIPTION",
                               colorize( contents_item->display_name(),
                                         ccb::domains::items::color_in_inventory( *(contents_item), viewer ) ) );
            info.emplace_back( vol_to_info( "CONTAINER", description + space, contents_volume ) );
        } else {
            std::string name;
            if( count > 1 ) {
                name += std::to_string( count ) + " ";
            }
            name += colorize( contents_item->display_name( count ),
                              ccb::domains::items::color_in_inventory( *(contents_item), viewer ) );
            info.emplace_back( "DESCRIPTION", name );
            info.emplace_back( "DESCRIPTION", description.translated() );
        }
    }
}

void ccb::domains::items::throwing_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /*batch*/,
                          bool /*debug*/ )
{
    if( item_self.is_null() ) {
        return;
    }

    if( !parts->test( iteminfo_parts::DESCRIPTION_THROW_BONUSES ) ) {
        return;
    }

    const itype *t = item_self.type;
    const throw_correction_data *base_correction = t->throw_correction ?
        &*t->throw_correction : nullptr;
    const bool has_bonus = base_correction &&
                           ( base_correction->damage_multiplier != 1.0f ||
                             base_correction->range_multiplier != 1.0f ||
                             base_correction->stamina_multiplier != 1.0f ||
                             base_correction->dispersion_multiplier != 1.0f ||
                             base_correction->speed_multiplier != 1.0f ||
                             base_correction->weight_multiplier != 1.0f );
    const throw_correction_data *mod_correction = t->gunmod && t->gunmod->throw_correction ?
        &*t->gunmod->throw_correction : nullptr;
    const bool has_mod_bonus = mod_correction &&
                               ( mod_correction->damage_multiplier != 1.0f ||
                                 mod_correction->range_multiplier != 1.0f ||
                                 mod_correction->stamina_multiplier != 1.0f ||
                                 mod_correction->dispersion_multiplier != 1.0f ||
                                 mod_correction->speed_multiplier != 1.0f ||
                                 mod_correction->weight_multiplier != 1.0f ||
                                 t->gunmod->throw_damage_add != 0.0f ||
                                 t->gunmod->throw_range_add != 0.0f ||
                                 t->gunmod->throw_stamina_add != 0.0f ||
                                 t->gunmod->throw_dispersion_add != 0.0f ||
                                 t->gunmod->throw_speed_add != 0.0f ||
                                 t->gunmod->throw_weight_add != 0.0f );
    if( !has_bonus && !has_mod_bonus ) {
        return;
    }

    insert_separation_line( info );
    info.emplace_back( "DESCRIPTION", _( "<bold>Throwing aid bonuses</bold>" ) );

    if( base_correction && base_correction->full_bonus_skill &&
        *base_correction->full_bonus_skill > 0 ) {
        info.emplace_back( "BASE", _( "Throwing skill for full bonuses: " ), "<num>",
                           iteminfo::lower_is_better, *base_correction->full_bonus_skill );
    }

    if( base_correction && base_correction->damage_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing damage: " ), "x<num>",
                           iteminfo::is_decimal, base_correction->damage_multiplier );
    }
    if( base_correction && base_correction->range_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing range: " ), "x<num>",
                           iteminfo::is_decimal, base_correction->range_multiplier );
    }
    if( base_correction && base_correction->stamina_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing stamina cost: " ), "x<num>",
                           iteminfo::is_decimal | iteminfo::lower_is_better,
                           base_correction->stamina_multiplier );
    }
    if( base_correction && base_correction->dispersion_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing dispersion: " ), "x<num>",
                           iteminfo::is_decimal | iteminfo::lower_is_better,
                           base_correction->dispersion_multiplier );
    }
    if( base_correction && base_correction->speed_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing time: " ), "x<num>",
                           iteminfo::is_decimal | iteminfo::lower_is_better,
                           base_correction->speed_multiplier );
    }
    if( base_correction && base_correction->weight_multiplier != 1.0f ) {
        info.emplace_back( "BASE", _( "Throwing effective weight: " ), "x<num>",
                           iteminfo::is_decimal, base_correction->weight_multiplier );
    }

    if( has_mod_bonus ) {
        const islot_gunmod &mod = *t->gunmod;
        info.emplace_back( "DESCRIPTION", _( "When installed on a wielded gun:" ) );
        if( mod_correction->full_bonus_skill && *mod_correction->full_bonus_skill > 0 ) {
            info.emplace_back( "BASE", _( "Throwing skill for full bonuses: " ), "<num>",
                               iteminfo::lower_is_better, *mod_correction->full_bonus_skill );
        }
        if( mod_correction->damage_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing damage: " ), "x<num>",
                               iteminfo::is_decimal, mod_correction->damage_multiplier );
        }
        if( mod.throw_damage_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing damage: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::show_plus, mod.throw_damage_add );
        }
        if( mod_correction->range_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing range: " ), "x<num>",
                               iteminfo::is_decimal, mod_correction->range_multiplier );
        }
        if( mod.throw_range_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing range: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::show_plus, mod.throw_range_add );
        }
        if( mod_correction->stamina_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing stamina cost: " ), "x<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better,
                               mod_correction->stamina_multiplier );
        }
        if( mod.throw_stamina_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing stamina cost: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::show_plus,
                               mod.throw_stamina_add );
        }
        if( mod_correction->dispersion_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing dispersion: " ), "x<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better,
                               mod_correction->dispersion_multiplier );
        }
        if( mod.throw_dispersion_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing dispersion: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::show_plus,
                               mod.throw_dispersion_add );
        }
        if( mod_correction->speed_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing time: " ), "x<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better,
                               mod_correction->speed_multiplier );
        }
        if( mod.throw_speed_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing time: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::show_plus,
                               mod.throw_speed_add );
        }
        if( mod_correction->weight_multiplier != 1.0f ) {
            info.emplace_back( "BASE", _( "Throwing effective weight: " ), "x<num>",
                               iteminfo::is_decimal, mod_correction->weight_multiplier );
        }
        if( mod.throw_weight_add != 0.0f ) {
            info.emplace_back( "BASE", _( "Throwing effective weight: " ), "<num>",
                               iteminfo::is_decimal | iteminfo::show_plus, mod.throw_weight_add );
        }
    }
}

void ccb::domains::items::properties_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                            bool debug )
{
    ccb::domains::items::properties_info( item_self, info, parts, batch, debug,
                                          g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::properties_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                            bool debug, const ccb::sim::WorldRuntime *world )
{
    if( item_self.is_null() ) {
        return;
    }

    insert_separation_line( info );

    if( parts->test( iteminfo_parts::BASE_RIGIDITY ) ) {
        bool not_rigid = false;
        if( const islot_armor *t = ccb::domains::items::find_armor_data( item_self ) ) {
            bool any_encumb_increase = std::any_of( t->data.begin(), t->data.end(),
            []( const armor_portion_data & data ) {
                return data.encumber != data.max_encumber;
            } );
            if( any_encumb_increase ) {
                info.emplace_back( "BASE",
                                   _( "* This item's pockets are <info>not rigid</info>.  Its"
                                      " volume and encumbrance increase with contents." ) );
                not_rigid = true;
            }
        }
        if( !not_rigid && !ccb::domains::items::all_pockets_rigid( item_self ) && !item_self.is_corpse() ) {
            info.emplace_back( "BASE",
                               _( "* This item's pockets are <info>not rigid</info>.  Its"
                                  " volume increases with contents." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_CONDUCTIVITY ) ) {
        if( !ccb::domains::items::conductive( item_self ) ) {
            info.emplace_back( "BASE", _( "* This item <good>does not "
                               "conduct</good> electricity." ) );
        } else if( item_self.has_flag( flag_CONDUCTIVE ) ) {
            info.emplace_back( "BASE",
                               _( "* This item effectively <bad>conducts</bad> "
                                  "electricity, as it has no guard." ) );
        } else {
            info.emplace_back( "BASE", _( "* This item <bad>conducts</bad> electricity." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_WEAPON_CATEGORY ) ) {
        if( !item_self.typeId()->weapon_category.empty() ) {
            std::string weapon_category_list = enumerate_as_string( item_self.typeId()->weapon_category,
            []( const weapon_category_id & e ) {
                return e->name().translated();
            }, enumeration_conjunction::and_ );
            info.emplace_back( "BASE", string_format( _( "* This item can be used as <good>%s</good>." ),
                    weapon_category_list ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_FLAGS ) ) {
        // concatenate base and acquired flags...
        cata::flat_set<flag_id> flags;
        flags.insert( item_self.get_flags().begin(), item_self.get_flags().end() );
        flags.insert( item_self.type->get_flags().begin(), item_self.type->get_flags().end() );
        flags.insert( item_self.tags_state().inherited_tags_cache.begin(), item_self.tags_state().inherited_tags_cache.end() );

        // ...and display those which have an info description
        for( const flag_id &e : sorted_lex( flags ) ) {
            const json_flag &f = e.obj();
            if( !f.info().empty() ) {
                info.emplace_back( "DESCRIPTION", string_format( "* %s", f.info() ) );
            }
        }
    }

    ccb::domains::items::armor_fit_info( item_self, info, parts, batch, debug, world );

    if( item_self.ethereal ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This item disappears as soon as its timer runs out, unless it is permanent or a comestible." ) );
    }

    if( item_self.has_flag( flag_RADIO_ACTIVATION ) &&
        parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION ) ) {
        if( item_self.has_flag( flag_RADIO_MOD ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item has been modified to listen to <info>radio "
                                  "signals</info>.  It can still be activated manually." ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item can only be activated by a <info>radio "
                                  "signal</info>." ) );
        }

        std::string signame;
        if( item_self.has_flag( flag_RADIOSIGNAL_1 ) ) {
            signame = _( "<color_c_red>red</color> radio signal" );
        } else if( item_self.has_flag( flag_RADIOSIGNAL_2 ) ) {
            signame = _( "<color_c_blue>blue</color> radio signal" );
        } else if( item_self.has_flag( flag_RADIOSIGNAL_3 ) ) {
            signame = _( "<color_c_green>green</color> radio signal" );
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION_CHANNEL ) ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "* It will be activated by the %s." ),
                                              signame ) );
        }

        if( item_self.has_flag( flag_BOMB ) && item_self.has_flag( flag_RADIO_INVOKE_PROC ) &&
            parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION_PROC ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* Activating this item with a <info>radio signal</info> will "
                                  "<neutral>detonate</neutral> it immediately." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_DIE ) && item_self.get_var( "die_num_sides", 0 ) != 0 ) {
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "* This item can be used as a <info>die</info>, "
                                             "and has <info>%d</info> sides." ),
                                          static_cast<int>( item_self.get_var( "die_num_sides",
                                                  0 ) ) ) );
    }
    diag_value const *activity_var_may = item_self.maybe_get_value( "activity_var" );
    if( activity_var_may != nullptr && activity_var_may->is_str() ) {
        info.emplace_back( "DESCRIPTION",
                           string_format(
                               _( "* This item is currently used by %s" ),
                               activity_var_may->str() ) );
    }

    if( get_craft_reservations().is_reserved_uid( item_self.uid().get_value() ) ) {
        const craft_reservation_index::record *rec =
            get_craft_reservations().record_for_item_uid( item_self.uid().get_value() );
        const character_id claimant = rec != nullptr ? rec->crafter : character_id();
        const character_id player_id = ( world != nullptr && world->primary_avatar() != nullptr )
                                       ? world->player().getID() : character_id();
        if( claimant.is_valid() && claimant == player_id ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item is <info>reserved</info> by a craft of yours left running." ) );
        } else if( npc *who = ( claimant.is_valid() && world != nullptr && world->creatures() != nullptr )
                              ? world->creatures()->find_npc( claimant ) : nullptr ) {
            info.emplace_back( "DESCRIPTION",
                               string_format(
                                   _( "* This item is <info>reserved</info> by a craft %s left running." ),
                                   who->get_name() ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item is <info>reserved</info> by a craft left running." ) );
        }
        if( item_self.has_flag( flag_USE_UPS ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* Its <bad>UPS charge is not protected</bad> and may be drained by anything." ) );
        }
    } else if( craft_reservation::contains_reserved( item_self ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This holds an item <info>reserved</info> by a craft, so it cannot be used for crafting." ) );
    }
}

