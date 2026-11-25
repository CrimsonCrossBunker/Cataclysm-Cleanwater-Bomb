#include "item_sub_internal.h"

using namespace ccb::internal::item_sub_split;

std::vector<std::pair<const item *, int>> get_item_duplicate_counts(
    const std::list<const item *> &items )
{
    std::vector<std::pair<item const *, int>> counted_items;
    for( const item *contents_item : items ) {
        bool found = false;
        for( std::pair<const item *, int> &content : counted_items ) {
            if( content.first->display_stacked_with( *contents_item ) ) {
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


void item::contents_info( std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                          bool /*debug*/ ) const
{
    if( ( toolmods().empty() && gunmods().empty() && contents.empty() ) ||
        !parts->test( iteminfo_parts::DESCRIPTION_CONTENTS ) ) {
        return;
    }
    const std::string space = "  ";

    for( const item *mod : is_gun() ? gunmods() : toolmods() ) {
        // mod_str = "(Integrated) Mod: %mod_name% (%mod_location%) "
        std::string mod_str;
        if( mod->is_irremovable() ) {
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

    const std::list<const item *> all_contents = contents.all_items_top();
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
                               colorize( contents_item->display_name(), contents_item->color_in_inventory() ) );
            info.emplace_back( vol_to_info( "CONTAINER", description + space, contents_volume ) );
        } else {
            std::string name;
            if( count > 1 ) {
                name += std::to_string( count ) + " ";
            }
            name += colorize( contents_item->display_name( count ), contents_item->color_in_inventory() );
            info.emplace_back( "DESCRIPTION", name );
            info.emplace_back( "DESCRIPTION", description.translated() );
        }
    }
}

void item::throwing_info( std::vector<iteminfo> &info, const iteminfo_query *parts, int /*batch*/,
                          bool /*debug*/ ) const
{
    if( is_null() ) {
        return;
    }

    if( !parts->test( iteminfo_parts::DESCRIPTION_THROW_BONUSES ) ) {
        return;
    }

    const itype *t = type;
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

void item::properties_info( std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                            bool debug ) const
{
    if( is_null() ) {
        return;
    }

    insert_separation_line( info );

    if( parts->test( iteminfo_parts::BASE_RIGIDITY ) ) {
        bool not_rigid = false;
        if( const islot_armor *t = find_armor_data() ) {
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
        if( !not_rigid && !all_pockets_rigid() && !is_corpse() ) {
            info.emplace_back( "BASE",
                               _( "* This item's pockets are <info>not rigid</info>.  Its"
                                  " volume increases with contents." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_CONDUCTIVITY ) ) {
        if( !conductive() ) {
            info.emplace_back( "BASE", _( "* This item <good>does not "
                               "conduct</good> electricity." ) );
        } else if( has_flag( flag_CONDUCTIVE ) ) {
            info.emplace_back( "BASE",
                               _( "* This item effectively <bad>conducts</bad> "
                                  "electricity, as it has no guard." ) );
        } else {
            info.emplace_back( "BASE", _( "* This item <bad>conducts</bad> electricity." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_WEAPON_CATEGORY ) ) {
        if( !typeId()->weapon_category.empty() ) {
            std::string weapon_category_list = enumerate_as_string( typeId()->weapon_category,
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
        flags.insert( get_flags().begin(), get_flags().end() );
        flags.insert( type->get_flags().begin(), type->get_flags().end() );
        flags.insert( inherited_tags_cache.begin(), inherited_tags_cache.end() );

        // ...and display those which have an info description
        for( const flag_id &e : sorted_lex( flags ) ) {
            const json_flag &f = e.obj();
            if( !f.info().empty() ) {
                info.emplace_back( "DESCRIPTION", string_format( "* %s", f.info() ) );
            }
        }
    }

    armor_fit_info( info, parts, batch, debug );

    if( ethereal ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This item disappears as soon as its timer runs out, unless it is permanent or a comestible." ) );
    }

    if( has_flag( flag_RADIO_ACTIVATION ) &&
        parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION ) ) {
        if( has_flag( flag_RADIO_MOD ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item has been modified to listen to <info>radio "
                                  "signals</info>.  It can still be activated manually." ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item can only be activated by a <info>radio "
                                  "signal</info>." ) );
        }

        std::string signame;
        if( has_flag( flag_RADIOSIGNAL_1 ) ) {
            signame = _( "<color_c_red>red</color> radio signal" );
        } else if( has_flag( flag_RADIOSIGNAL_2 ) ) {
            signame = _( "<color_c_blue>blue</color> radio signal" );
        } else if( has_flag( flag_RADIOSIGNAL_3 ) ) {
            signame = _( "<color_c_green>green</color> radio signal" );
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION_CHANNEL ) ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "* It will be activated by the %s." ),
                                              signame ) );
        }

        if( has_flag( flag_BOMB ) && has_flag( flag_RADIO_INVOKE_PROC ) &&
            parts->test( iteminfo_parts::DESCRIPTION_RADIO_ACTIVATION_PROC ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* Activating this item with a <info>radio signal</info> will "
                                  "<neutral>detonate</neutral> it immediately." ) );
        }
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_DIE ) && this->get_var( "die_num_sides", 0 ) != 0 ) {
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "* This item can be used as a <info>die</info>, "
                                             "and has <info>%d</info> sides." ),
                                          static_cast<int>( this->get_var( "die_num_sides",
                                                  0 ) ) ) );
    }
    diag_value const *activity_var_may = maybe_get_value( "activity_var" );
    if( activity_var_may != nullptr && activity_var_may->is_str() ) {
        info.emplace_back( "DESCRIPTION",
                           string_format(
                               _( "* This item is currently used by %s" ),
                               activity_var_may->str() ) );
    }

    if( get_craft_reservations().is_reserved_uid( uid().get_value() ) ) {
        const craft_reservation_index::record *rec =
            get_craft_reservations().record_for_item_uid( uid().get_value() );
        const character_id claimant = rec != nullptr ? rec->crafter : character_id();
        if( claimant.is_valid() && claimant == get_player_character().getID() ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item is <info>reserved</info> by a craft of yours left running." ) );
        } else if( npc *who = claimant.is_valid() ? g->find_npc( claimant ) : nullptr ) {
            info.emplace_back( "DESCRIPTION",
                               string_format(
                                   _( "* This item is <info>reserved</info> by a craft %s left running." ),
                                   who->get_name() ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item is <info>reserved</info> by a craft left running." ) );
        }
        if( has_flag( flag_USE_UPS ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* Its <bad>UPS charge is not protected</bad> and may be drained by anything." ) );
        }
    } else if( craft_reservation::contains_reserved( *this ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This holds an item <info>reserved</info> by a craft, so it cannot be used for crafting." ) );
    }
}

