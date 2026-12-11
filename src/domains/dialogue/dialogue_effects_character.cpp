#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_companion_mission( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    str_or_var id = get_str_or_var( jo.get_member( member ), member, true );
    return [id]( dialogue const & d ) {
        std::string role_id = id.evaluate( d );
        d.actor( true )->set_companion_mission( role_id );
    };
}

talk_effect_fun_t::func f_add_effect( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    str_or_var new_effect = get_str_or_var( jo.get_member( member ), member, true );
    bool permanent = false;
    bool force = jo.get_bool( "force", false );
    duration_or_var dov_duration;
    dbl_or_var dov_intensity;
    if( jo.has_string( "duration" ) ) {
        const std::string dur_string = jo.get_string( "duration" );
        if( dur_string == "PERMANENT" ) {
            permanent = true;
            dov_duration = 1_turns;
        } else {
            optional( jo, false, "duration", dov_duration, 1000_turns );
        }
    } else {
        mandatory( jo, false, "duration", dov_duration );
    }
    optional( jo, false, "intensity", dov_intensity, 0 );
    str_or_var target;
    optional( jo, false, "target_part", target, "bp_null" );

    return ::dialogue_action::add_effect( is_npc, std::move( new_effect ), std::move( dov_duration ),
                                          std::move( target ), permanent, force, std::move( dov_intensity ) );
}

talk_effect_fun_t::func f_remove_effect( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    std::vector < str_or_var > old_effects;
    if( jo.has_string( member ) ) {
        old_effects.emplace_back( get_str_or_var( jo.get_member( member ), member ) );
    } else if( jo.has_array( member ) ) {
        for( JsonValue jv : jo.get_array( member ) ) {
            old_effects.emplace_back( get_str_or_var( jv, member ) );
        }
    }

    str_or_var target;
    optional( jo, false, "target_part", target, "bp_null" );

    return ::dialogue_action::remove_effects( is_npc, std::move( old_effects ), std::move( target ) );
}

talk_effect_fun_t::func f_add_trait( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    str_or_var new_trait = get_str_or_var( jo.get_member( member ), member, true );
    str_or_var new_variant;

    optional( jo, false, "variant", new_variant );

    return ::dialogue_action::replace_mutation( is_npc, std::move( new_trait ),
            std::move( new_variant ) );
}

talk_effect_fun_t::func f_activate_trait( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var new_trait = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, new_trait]( dialogue const & d ) {
        d.actor( is_npc )->activate_mutation( trait_id( new_trait.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_deactivate_trait( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var new_trait = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, new_trait]( dialogue const & d ) {
        d.actor( is_npc )->deactivate_mutation( trait_id( new_trait.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_remove_trait( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    str_or_var old_trait = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, old_trait]( dialogue const & d ) {
        d.actor( is_npc )->unset_mutation( trait_id( old_trait.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_remove_category( const JsonObject &jo,
        std::string_view member,
        std::string_view,
        bool is_npc )
{
    str_or_var category = get_str_or_var( jo.get_member( member ), member, true );

    return [is_npc, category]( dialogue const & d ) {
        Character *ch = d.actor( is_npc )->get_character();

        const mutation_category_id cat_id( category.evaluate( d ) );

        std::vector < trait_id > to_remove;

        for( const trait_id &mut : ch->get_mutations() ) {
            const mutation_branch &branch = mut.obj();

            if( std::find( branch.category.begin(),
                           branch.category.end(),
                           cat_id ) != branch.category.end() ) {
                to_remove.push_back( mut );
            }
        }

        for( const trait_id &mut : to_remove ) {
            ch->unset_mutation( mut );
        }
    };
}

talk_effect_fun_t::func f_remove_mutation_type( const JsonObject &jo,
        std::string_view member,
        std::string_view,
        bool is_npc )
{
    str_or_var type = get_str_or_var( jo.get_member( member ), member, true );

    return [is_npc, type]( dialogue const & d ) {
        Character *ch = d.actor( is_npc )->get_character();

        const std::string type_id = type.evaluate( d );

        std::vector < trait_id > to_remove;

        for( const trait_id &mut : ch->get_mutations() ) {
            const mutation_branch &branch = mut.obj();

            if( branch.types.count( type_id ) > 0 ) {
                to_remove.push_back( mut );
            }
        }

        for( const trait_id &mut : to_remove ) {
            ch->unset_mutation( mut );
        }
    };
}

talk_effect_fun_t::func f_learn_martial_art( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var ma_to_learn = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, ma_to_learn]( dialogue const & d ) {
        d.actor( is_npc )->learn_martial_art( matype_id( ma_to_learn.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_forget_martial_art( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var ma_to_forget = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, ma_to_forget]( dialogue const & d ) {
        d.actor( is_npc )->forget_martial_art( matype_id( ma_to_forget.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_mutate( const JsonObject &jo, std::string_view member,
                                  std::string_view, bool is_npc )
{
    dbl_or_var highest_cat = get_dbl_or_var( jo, member, true, 0 );
    const bool use_vitamins = jo.get_bool( "use_vitamins", true );
    return [is_npc, highest_cat, use_vitamins]( dialogue & d ) {
        d.actor( is_npc )->mutate( highest_cat.evaluate( d ), use_vitamins );
    };
}

talk_effect_fun_t::func f_mutate_category( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var mut_cat = get_str_or_var( jo.get_member( member ), member, true, "" );
    const bool use_vitamins = jo.get_bool( "use_vitamins", true );
    const bool true_random = jo.get_bool( "true_random", false );
    return [is_npc, mut_cat, use_vitamins, true_random]( dialogue const & d ) {
        d.actor( is_npc )->mutate_category( mutation_category_id( mut_cat.evaluate( d ) ), use_vitamins,
                                            true_random );
    };
}

talk_effect_fun_t::func f_mutate_towards( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var trait = get_str_or_var( jo.get_member( member ), member, true, "" );
    str_or_var mut_cat;
    optional( jo, false, "category", mut_cat );

    const bool use_vitamins = jo.get_bool( "use_vitamins", true );

    return [is_npc, trait, mut_cat, use_vitamins]( dialogue const & d ) {
        d.actor( is_npc )->mutate_towards( trait_id( trait.evaluate( d ) ),
                                           mutation_category_id( mut_cat.evaluate( d ) ), use_vitamins );
    };
}

talk_effect_fun_t::func f_set_trait_purifiability( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var trait = get_str_or_var( jo.get_member( member ), member, true, "" );
    const bool purifiable = jo.get_bool( "purifiable", true );

    return [is_npc, trait, purifiable]( dialogue const & d ) {
        d.actor( is_npc )->set_trait_purifiability( trait_id( trait.evaluate( d ) ), purifiable );
    };
}

talk_effect_fun_t::func f_add_bionic( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    str_or_var new_bionic = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, new_bionic]( dialogue const & d ) {
        d.actor( is_npc )->add_bionic( bionic_id( new_bionic.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_lose_bionic( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc )
{
    str_or_var old_bionic = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, old_bionic]( dialogue const & d ) {
        d.actor( is_npc )->remove_bionic( bionic_id( old_bionic.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_pick_bodypart( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    var_info var = read_var_info( jo.get_object( member ) );

    std::optional < str_or_var > whitelist_flag;
    optional( jo, false, "whitelist_flag", whitelist_flag );
    std::optional < str_or_var > blacklist_flag;
    optional( jo, false, "blacklist_flag", blacklist_flag );

    std::vector < str_or_var > whitelist_type;
    std::vector < str_or_var > blacklist_type;

    if( jo.has_array( "whitelist_type" ) ) {
        for( JsonValue jv : jo.get_array( "whitelist_type" ) ) {
            whitelist_type.emplace_back( get_str_or_var( jv, "whitelist_type" ) );
        }
    }

    if( jo.has_array( "blacklist_type" ) ) {
        for( JsonValue jv : jo.get_array( "blacklist_type" ) ) {
            blacklist_type.emplace_back( get_str_or_var( jv, "blacklist_type" ) );
        }
    }
    std::optional < bool > wounded;
    if( jo.has_bool( "wounded" ) ) {
        wounded = jo.get_bool( "wounded" );
    }

    const bool pick_random = jo.get_bool( "pick_random", false );

    const bool allow_cancel = jo.get_bool( "allow_cancel", false );

    translation title = to_translation( "Select an option." );
    jo.read( "title", title );

    return [is_npc, var, whitelist_flag, blacklist_flag, whitelist_type,
    blacklist_type, wounded, pick_random, allow_cancel, title]( dialogue & d ) {

        std::vector < bodypart_id > final_bp;
        for( const bodypart_id &bp_id : d.actor( is_npc )->get_all_body_parts(
                 get_body_part_flags::only_main | get_body_part_flags::sorted ) ) {

            // doesn't have bp type we want
            for( const str_or_var &bp_type_var : whitelist_type ) {
                const bp_type type = io::string_to_enum < bp_type > ( bp_type_var.evaluate( d ) );
                if( !bp_id->has_type( type ) ) {
                    continue;
                }
            }

            // has no flag we want
            if( whitelist_flag.has_value() &&
                !bp_id->has_flag( json_character_flag( whitelist_flag.value().evaluate( d ) ) ) ) {
                continue;
            }

            // has type we do not want
            for( const str_or_var &bp_type_var : blacklist_type ) {
                const bp_type type = io::string_to_enum < bp_type > ( bp_type_var.evaluate( d ) );
                if( bp_id->has_type( type ) ) {
                    continue;
                }
            }

            // has flag we do not want
            if( blacklist_flag.has_value() &&
                bp_id->has_flag( json_character_flag( blacklist_flag.value().evaluate( d ) ) ) ) {
                continue;
            }

            if( wounded.has_value() ) {
                Character *you = d.actor( is_npc )->get_character();

                if( wounded.value() && !you->get_part( bp_id )->has_wounds() ) {
                    // ask for wounded bp, but bp is not wounded
                    continue;
                }

                if( !wounded.value() && you->get_part( bp_id )->has_wounds() ) {
                    // ask for healthy bp, but bp is wounded
                    continue;
                }

            }

            final_bp.emplace_back( bp_id );
        }

        if( final_bp.empty() ) {
            return;
        }

        // pick_random, or list contain only 1 bodypart, or talker is not avatar
        Character *target = d.actor( is_npc )->get_character();
        ccb::sim::WorldRuntime *const rt =
            ( target != nullptr && target->world() != nullptr ) ? target->world() : d.world();
        if( pick_random || final_bp.size() == 1 || target == nullptr || rt == nullptr ||
            rt->primary_avatar() == nullptr || target != &rt->player() ) {
            const bodypart_id picked_bp = random_entry( d.world(),  final_bp );
            write_var_value( var.type, var.name, &d, picked_bp.id().str() );
            return;
        }


        const int picked_idx = prompt_pick_bodypart( rt, title.translated(), final_bp, allow_cancel );

        if( picked_idx < 0 || static_cast<size_t>( picked_idx ) >= final_bp.size() ) {
            return;
        }

        const bodypart_id picked_bp = final_bp[picked_idx];
        write_var_value( var.type, var.name, &d, picked_bp.id().str() );
    };
}

talk_effect_fun_t::func f_add_wound( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    str_or_var bodypart_var;
    mandatory( jo, false, member, bodypart_var );

    str_or_var wound_to_be_added_var;
    optional( jo, false, "wound_id", wound_to_be_added_var );

    return [is_npc, bodypart_var, wound_to_be_added_var]( dialogue & d ) {

        bodypart *bp =
            d.actor( is_npc )->get_character()->get_part( bodypart_id( bodypart_var.evaluate( d ) ) );

        wound_type_id wound_to_be_added = wound_type_id( wound_to_be_added_var.evaluate( d ) );

        bp->add_or_worsen_wound( wound_to_be_added );
    };
}

talk_effect_fun_t::func f_recalculate_enchantment_cache( const JsonObject &, std::string_view,
        std::string_view, bool is_npc )
{
    return [is_npc]( dialogue & d ) {
        if( d.actor( is_npc )->get_character() ) {
            d.actor( is_npc )->get_character()->recalculate_enchantment_cache();
        }
    };
}

talk_effect_fun_t::func f_remove_wound( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    str_or_var bodypart_var;
    mandatory( jo, false, member, bodypart_var );

    std::vector < str_or_var > wound_to_be_removed_var;
    if( jo.has_array( "wound_id" ) ) {
        for( JsonValue jv : jo.get_array( "wound_id" ) ) {
            wound_to_be_removed_var.emplace_back( get_str_or_var( jv, member ) );
        }
    }

    return [is_npc, bodypart_var, wound_to_be_removed_var]( dialogue & d ) {

        bodypart *bp =
            d.actor( is_npc )->get_character()->get_part( bodypart_id( bodypart_var.evaluate( d ) ) );

        std::vector < wound_type_id > wound_to_be_removed;
        wound_to_be_removed.reserve( wound_to_be_removed_var.size() );
        for( const str_or_var &v : wound_to_be_removed_var ) {
            wound_to_be_removed.emplace_back( v.evaluate( d ) );
        }

        for( const wound_type_id &wd_id : wound_to_be_removed ) {
            bp->remove_all_wounds_of_type( wd_id );
        }

    };
}

talk_effect_fun_t::func f_add_morale( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc )
{
    str_or_var new_type = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var dov_bonus = get_dbl_or_var( jo, "bonus" );
    dbl_or_var dov_max_bonus = get_dbl_or_var( jo, "max_bonus" );
    duration_or_var dov_duration = get_duration_or_var( jo, "duration", false, 1_hours );
    duration_or_var dov_decay_start = get_duration_or_var( jo, "decay_start", false, 30_minutes );
    const bool capped = jo.get_bool( "capped", false );
    return [is_npc, new_type, dov_bonus, dov_max_bonus, dov_duration, dov_decay_start,
    capped]( dialogue & d ) {
        d.actor( is_npc )->add_morale( morale_type( new_type.evaluate( d ) ),
                                       dov_bonus.evaluate( d ),
                                       dov_max_bonus.evaluate( d ),
                                       dov_duration.evaluate( d ),
                                       dov_decay_start.evaluate( d ),
                                       capped );
    };
}

talk_effect_fun_t::func f_lose_morale( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc )
{
    str_or_var old_morale = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, old_morale]( dialogue const & d ) {
        d.actor( is_npc )->remove_morale( morale_type( old_morale.evaluate( d ) ) );
    };
}

talk_effect_fun_t::func f_add_addiction( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var addiction = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var strength = get_dbl_or_var( jo, "strength" );
    return [is_npc, addiction, strength]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->add_addiction( addiction_id( addiction.evaluate( d ) ), strength.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_lose_addiction( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var addiction = get_str_or_var( jo.get_member( member ), member, true );
    return [is_npc, addiction]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->rem_addiction( addiction_id( addiction.evaluate( d ) ) );
        }
    };
}

talk_effect_fun_t::func f_vomit( bool is_npc )
{
    return [is_npc]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->vomit();
        }
    };
}

talk_effect_fun_t::func f_fall_asleep( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc )
{
    duration_or_var duration = get_duration_or_var( jo, member, true );
    return [is_npc, duration]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->fall_asleep( duration.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_heal_all( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc )
{
    dbl_or_var amount = get_dbl_or_var( jo, member );
    return [is_npc, amount]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->healall( amount.evaluate( d ) );
        }
    };
}

talk_effect_fun_t::func f_hurt_all( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc )
{
    dbl_or_var amount = get_dbl_or_var( jo, member );
    return [is_npc, amount]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( target ) {
            target->hurtall( amount.evaluate( d ), nullptr );
        }
    };
}

talk_effect_fun_t::func f_fill_stomach( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc )
{
    dbl_or_var capacity_fraction = get_dbl_or_var( jo, member );
    dbl_or_var calories_per_ml = get_dbl_or_var( jo, "calories_per_ml" );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [is_npc, capacity_fraction, calories_per_ml, true_eocs,
    false_eocs]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        if( !target ) {
            return;
        }
        const int desired_ml = static_cast < int >(
                                   units::to_milliliter( target->metabolism().stomach.capacity( *target ) ) *
                                   capacity_fraction.evaluate( d ) );
        const int amount_ml = std::max( desired_ml -
                                        units::to_milliliter( target->metabolism().stomach.contains() ), 0 );
        const units::volume amount = units::from_milliliter( amount_ml );
        if( amount > 0_ml ) {
            target->metabolism().stomach.mod_calories( static_cast < int >( amount_ml *
                    calories_per_ml.evaluate( d ) ) );
            target->metabolism().stomach.mod_contents( amount );
            run_eoc_vector( true_eocs, d );
        } else {
            run_eoc_vector( false_eocs, d );
        }
    };
}

talk_effect_fun_t::func f_marlossify( bool is_npc,
                                      const std::optional < var_info > &target_var )
{
    return [is_npc, target_var]( dialogue & d ) {
        talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
        const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
        ccb::sim::WorldRuntime *const rt =
            ( actor_creature != nullptr && actor_creature->world() != nullptr )
            ? actor_creature->world()
            : d.world();
        cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
        map &here = rt->current_map();
        const tripoint_bub_ms target = target_var.has_value() ?
                                       here.get_bub( read_var_value( *target_var, d ).tripoint() ) :
                                       d.actor( is_npc )->pos_bub( here );
        fungal_effects().marlossify( here, target );
    };
}

talk_effect_fun_t::func f_marlossify_location( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    return f_marlossify( is_npc, read_var_info( jo.get_object( member ) ) );
}

talk_effect_fun_t::func f_add_memorial( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    translation_or_var male = get_translation_or_var( jo.get_member( member ), member, true );
    translation_or_var female = male;
    optional( jo, false, "female", female );
    return [is_npc, male, female]( dialogue & d ) {
        Character *target = d.actor( is_npc )->get_character();
        ccb::sim::WorldRuntime *const rt =
            ( target != nullptr && target->world() != nullptr ) ? target->world() : d.world();
        if( target && rt != nullptr && rt->primary_avatar() != nullptr &&
            target == &rt->player() ) {
            rt->memorial()->add( male.evaluate( d ).translated(), female.evaluate( d ).translated() );
        }
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun
