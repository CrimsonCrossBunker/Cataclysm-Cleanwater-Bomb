#include "domains/character/mutation.h"

#include <string>
#include <utility>
#include <vector>

#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/weighted_list.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

std::string trait_and_var::name() const
{
    return trait->name( variant );
}

std::string trait_and_var::desc() const
{
    return trait->desc( variant );
}

void mutation_variant::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    mandatory( jo, false, "name", alt_name );
    mandatory( jo, false, "description", alt_description );

    optional( jo, false, "append_desc", append_desc );
    optional( jo, false, "weight", weight );
}

void mutation_variant::deserialize( const JsonObject &jo )
{
    load( jo );
}

int mutation_branch::bionic_slot_bonus( const bodypart_str_id &part ) const
{
    const auto iter = bionic_slot_bonuses.find( part );
    if( iter == bionic_slot_bonuses.end() ) {
        return 0;
    } else {
        return iter->second;
    }
}

void mutation_branch::set_platform_text( const std::string &name,
        const std::string &description )
{
    set_platform_text( no_translation( name ), no_translation( description ) );
}

void mutation_branch::set_platform_text( translation name, translation description )
{
    raw_name = std::move( name );
    raw_desc = std::move( description );
}

void mutation_branch::set_platform_spawn_item( const std::string &item,
        const std::string &message )
{
    set_platform_spawn_item( item, no_translation( message ) );
}

void mutation_branch::set_platform_spawn_item( const std::string &item, translation message )
{
    spawn_item = itype_id( item );
    raw_spawn_item_message = std::move( message );
}

void mutation_branch::set_platform_ranged_mutation( const std::string &item,
        const std::string &message )
{
    set_platform_ranged_mutation( item, no_translation( message ) );
}

void mutation_branch::set_platform_ranged_mutation( const std::string &item,
        translation message )
{
    ranged_mutation = itype_id( item );
    raw_ranged_mutation_message = std::move( message );
}

void mutation_branch::set_platform_bionic_slot_bonus( const bodypart_str_id &part,
        const int amount )
{
    bionic_slot_bonuses[part] = amount;
}

int mutation_branch::universal_bionic_slot_bonus() const
{
    return universal_bionic_slots;
}

void mutation_branch::set_platform_universal_bionic_slots( const int amount )
{
    universal_bionic_slots = amount;
}

std::string mutation_branch::spawn_item_message() const
{
    return raw_spawn_item_message.translated();
}

std::string mutation_branch::ranged_mutation_message() const
{
    return raw_ranged_mutation_message.translated();
}

std::string mutation_branch::name( const std::string &variant ) const
{
    auto variter = variants.find( variant );
    if( variant.empty() || variter == variants.end() ) {
        return raw_name.translated();
    }

    return variter->second.alt_name.translated();
}

std::string mutation_branch::desc( const std::string &variant ) const
{
    auto variter = variants.find( variant );
    if( variant.empty() || variter == variants.end() ) {
        return raw_desc.translated();
    }

    if( variter->second.append_desc ) {
        return string_format( "%s  %s", raw_desc.translated(),
                              variter->second.alt_description.translated() );
    }
    return variter->second.alt_description.translated();
}

const mutation_variant *mutation_branch::pick_variant(
    const ccb::sim::WorldRuntime *world ) const
{
    weighted_int_list<const mutation_variant *> options;
    for( const std::pair<const std::string, mutation_variant> &cur : variants ) {
        options.add( &cur.second, cur.second.weight );
    }

    const mutation_variant **picked = options.pick( ccb::sim::random::bits( world ) );

    if( picked == nullptr ) {
        return nullptr;
    }
    return *picked;
}

const mutation_variant *mutation_branch::variant( const std::string &id ) const
{
    auto iter = variants.find( id );
    if( id.empty() || iter == variants.end() ) {
        return nullptr;
    }

    return &iter->second;
}

const mutation_variant *mutation_branch::pick_variant_menu(
    ccb::sim::WorldRuntime *const world ) const
{
    if( variants.empty() ) {
        return nullptr;
    }
    std::vector<const mutation_variant *> options;
    options.reserve( variants.size() );
    for( const std::pair<const std::string, mutation_variant> &var : variants ) {
        options.emplace_back( &var.second );
    }
    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    menu_opts.reserve( options.size() );
    for( const mutation_variant *var : options ) {
        menu_opts.push_back( { var->id, name( var->id ), true, desc( var->id ) } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "mutation_branch::pick_variant_menu",
                    string_format( _( "Pick variant for: %s" ), name() ),
                    std::move( menu_opts ), false ) );
    if( ans == nullptr ) {
        if( world != nullptr && ccb::sim::active_choice_session( world ) != nullptr ) {
            return nullptr;
        }
        return options.front();
    }
    if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= options.size() ) {
        return options.front();
    }

    return options[*ans->selected_index];
}
