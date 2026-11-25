#include "scripting/lua_platform/content_items_ext/content_items_ext_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

namespace
{

cast_spell_actor read_spell_action( const sol::table &options )
{
    cast_spell_actor action;
    action.item_spell = spell_id( options.get<std::string>( "spell" ) );
    action.spell_level = item_option_int( options.get<std::int64_t>( "level" ), "item spell level" );
    if( action.item_spell.is_empty() ) {
        throw std::invalid_argument( "item spell action requires a spell id" );
    }
    action.no_fail = options.get_or( "no_fail", false );
    action.need_worn = options.get_or( "need_worn", false );
    action.need_wielding = options.get_or( "need_wielding", false );
    action.mundane = options.get_or( "mundane", false );
    return action;
}

} // namespace

void item_deploy_furniture( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &id )
{
    require_building_handle( token, def, "item" );
    if( id.empty() ) {
        throw std::invalid_argument( "item deployment requires a furniture id" );
    }
    def.deploy_furniture = id;
}

void item_deploy_appliance( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &base_id )
{
    require_building_handle( token, def, "item" );
    if( base_id.empty() ) {
        throw std::invalid_argument( "item deployment requires an appliance base item id" );
    }
    def.deploy_appliance = base_id;
}

void item_reveal_map( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::map_reveal reveal;
    reveal.radius = options.get<std::int64_t>( "radius" );
    reveal.atlas_jurisdiction = options.get_or( "atlas_jurisdiction", std::string() );
    reveal.message = read_text_option( options, "message", {}, "map reveal message" );
    if( const auto targets = options.get<sol::optional<sol::table>>( "terrains" ) ) {
        const std::size_t count = require_dense_array( *targets, "map reveal terrains", 0 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table target = targets->raw_get<sol::table>( index );
            reveal.terrains.emplace_back( target.get<std::string>( "id" ),
                                          io::string_to_enum<ot_match_type>( target.get_or( "match", std::string( "CONTAINS" ) ) ) );
        }
    }
    def.reveal_map = std::move( reveal );
}

void item_native_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const std::string &action )
{
    require_building_handle( token, def, "item" );
    if( !Item_factory::has_parameterless_iuse( action ) ) {
        throw std::invalid_argument( "Unknown or unavailable native item action '" + action + "'" );
    }
    def.native_use_actions.insert( action );
}

void item_capture_creature( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &size )
{
    require_building_handle( token, def, "item" );
    if( Creature::size_map.count( size ) == 0 ) {
        throw std::invalid_argument( "item capture requires a native creature size" );
    }
    def.capture_size = size;
    def.capture_on_use = true;
}

void item_link_cable( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::cable_link_data data;
    link_up_actor &actor = data.actor;
    actor.cable_length = item_option_int( options.get_or<std::int64_t>( "cable_length", -1 ),
                                          "cable length" );
    actor.charge_rate = units::from_milliwatt( options.get_or<std::int64_t>( "charge_milliwatts", 0 ) );
    actor.efficiency = item_option_float( options, "efficiency", 0.85 );
    actor.move_cost = item_option_int( options.get_or<std::int64_t>( "move_cost", 5 ),
                                       "cable link move cost" );
    actor.targets = { link_state::no_link, link_state::vehicle_port };
    if( const auto targets = options.get<sol::optional<sol::table>>( "targets" ) ) {
        actor.targets.clear();
        const std::size_t count = require_dense_array( *targets, "cable link targets", 0 );
        for( std::size_t i = 1; i <= count; ++i ) {
            actor.targets.insert( io::string_to_enum<link_state>( targets->raw_get<std::string>( i ) ) );
        }
    }
    if( const auto extend = options.get<sol::optional<sol::table>>( "can_extend" ) ) {
        const std::size_t count = require_dense_array( *extend, "cable extension IDs", 0 );
        for( std::size_t i = 1; i <= count; ++i ) {
            actor.can_extend.insert( extend->raw_get<std::string>( i ) );
        }
    }
    data.ammo_scale = read_nonnegative_item_int( options, "ammo_scale" );
    data.menu_text = read_text_option( options, "menu_text", {}, "cable link menu text" );
    actor.menu_text = data.menu_text.native();
    def.cable_link.emplace( std::move( data ) );
}

void item_deploy_monster( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::monster_deployment_data data;
    place_monster_iuse &actor = data.actor;
    actor.mtypeid = mtype_id( options.get<std::string>( "monster" ) );
    if( actor.mtypeid.is_empty() || actor.mtypeid.is_null() ) {
        throw std::invalid_argument( "item monster deployment needs a monster type ID" );
    }
    actor.place_randomly = options.get_or( "place_randomly", false );
    actor.is_pet = options.get_or( "is_pet", false );
    actor.moves = item_option_int( options.get_or<std::int64_t>( "moves", 100 ),
                                   "monster deployment moves" );
    actor.difficulty = item_option_int( options.get_or<std::int64_t>( "difficulty", 0 ),
                                        "monster programming difficulty" );
    actor.need_charges = read_nonnegative_item_int( options, "need_charges" ).value_or( 0 );
    if( const auto skills = options.get<sol::optional<sol::table>>( "skills" ) ) {
        const std::size_t count = require_dense_array( *skills, "monster deployment skills", 0 );
        for( std::size_t i = 1; i <= count; ++i ) {
            actor.skills.emplace( skills->raw_get<std::string>( i ) );
        }
    }
    data.friendly_message = read_text_option( options, "friendly_message", {},
        "friendly deployment message" );
    data.hostile_message = read_text_option( options, "hostile_message", {},
        "hostile deployment message" );
    actor.friendly_msg = data.friendly_message.native();
    actor.hostile_msg = data.hostile_message.native();
    def.monster_deployment.emplace( std::move( data ) );
}

void item_firestarter( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const sol::table &options )
{
    require_building_handle( token, def, "item" );
    firestarter_actor actor;
    actor.moves_cost_fast = item_option_int( options.get_or<std::int64_t>( "moves", 100 ),
        "firestarter moves" );
    actor.moves_cost_slow = item_option_int( options.get_or<std::int64_t>( "moves_slow", 1000 ),
        "firestarter slow moves" );
    actor.need_sunlight = options.get_or( "need_sunlight", false );
    if( const auto qualities = options.get<sol::optional<sol::table>>( "qualities_needed" ) ) {
        for( const auto &entry : *qualities ) {
            if( entry.first.get_type() != sol::type::string || !entry.second.is<lua_Integer>() ) {
                throw std::invalid_argument( "firestarter qualities need IDs and integer levels" );
            }
            actor.qualities_needed.emplace( quality_id( entry.first.as<std::string>() ),
                                            item_option_int( entry.second.as<std::int64_t>(),
                                                    "firestarter quality level" ) );
        }
    }
    def.fire_starting.emplace( std::move( actor ) );
}

void item_place_trap( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    const auto read_placement = []( const sol::table & source, place_trap_actor::data & placement ) {
        placement.trap = trap_str_id( source.get<std::string>( "trap" ) );
        if( placement.trap.is_empty() || placement.trap.is_null() ) {
            throw std::invalid_argument( "item trap placement needs a trap ID" );
        }
        placement.moves = item_option_int( source.get_or<std::int64_t>( "moves", 100 ),
                                           "trap placement moves" );
        placement.practice = item_option_int( source.get_or<std::int64_t>( "practice", 0 ),
                                              "trap placement practice" );
        authored_text message = read_text_option( source, "message", {}, "trap placement message" );
        placement.done_message = message.native();
        return message;
    };
    item_definition_data::trap_placement_data data;
    place_trap_actor &actor = data.actor;
    data.message = read_placement( options, actor.unburied_data );
    actor.allow_underwater = options.get_or( "allow_underwater", false );
    actor.allow_under_player = options.get_or( "allow_under_player", false );
    actor.needs_solid_neighbor = options.get_or( "needs_solid_neighbor", false );
    if( const auto terrain = options.get<sol::optional<std::string>>( "needs_neighbor_terrain" ) ) {
        actor.needs_neighbor_terrain = ter_str_id( *terrain );
    }
    if( const auto outer = options.get<sol::optional<std::string>>( "outer_layer_trap" ) ) {
        actor.outer_layer_trap = trap_str_id( *outer );
    }
    const auto buried = options.get<sol::optional<sol::table>>( "buried" );
    data.bury_question = read_text_option( options, "bury_question", {}, "trap burial question" );
    if( static_cast<bool>( buried ) != !data.bury_question.empty() ) {
        throw std::invalid_argument( "buried trap placement needs both a prompt and a buried trap" );
    }
    if( buried ) {
        actor.bury_question = data.bury_question.native();
        data.buried_message = read_placement( *buried, actor.buried_data );
    }
    def.trap_placement.emplace( std::move( data ) );
}

void item_message_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &options )
{
    require_building_handle( token, def, "item" );
    def.use_message = item_definition_data::use_message_data{
        read_text_option( options, "message", {}, "item use message" ),
        read_text_option( options, "menu_text", {}, "item use message menu text" )
    };
}

void item_heal( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                const sol::table &options )
{
    require_building_handle( token, def, "item" );
    heal_actor treatment;
    treatment.move_cost = item_option_int( options.get<std::int64_t>( "move_cost" ),
                                           "healing move cost" );
    treatment.limb_power = item_option_float( options, "limb_power", 0.0 );
    treatment.head_power = item_option_float( options, "head_power", 0.8f * treatment.limb_power );
    treatment.torso_power = item_option_float( options, "torso_power", 1.5f * treatment.limb_power );
    treatment.limb_scaling = item_option_float( options, "limb_scaling", 0.25f * treatment.limb_power );
    const double ratio = treatment.limb_power < 0.0001f ? 0.0 :
                         static_cast<double>( treatment.limb_scaling / treatment.limb_power );
    treatment.head_scaling = item_option_float( options, "head_scaling", ratio * treatment.head_power );
    treatment.torso_scaling = item_option_float( options, "torso_scaling",
        ratio * treatment.torso_power );
    treatment.bandages_power = item_option_float( options, "bandages_power", 0.0 );
    treatment.bandages_scaling = item_option_float( options, "bandages_scaling",
        0.25f * treatment.bandages_power );
    treatment.disinfectant_power = item_option_float( options, "disinfectant_power", 0.0 );
    treatment.disinfectant_scaling = item_option_float( options, "disinfectant_scaling",
        0.25f * treatment.disinfectant_power );
    treatment.bleed = item_option_int( options.get_or<std::int64_t>( "bleed", 0 ),
                                       "healing bleeding reduction" );
    treatment.bite = item_option_float( options, "bite", 0.0 );
    treatment.infect = item_option_float( options, "infect", 0.0 );
    if( treatment.move_cost < 0 ||
        !( treatment.limb_power || treatment.head_power || treatment.torso_power ||
           treatment.bandages_power || treatment.bleed || treatment.disinfectant_power ||
           treatment.bite || treatment.infect ) ) {
        throw std::invalid_argument( "item healing requires a nonnegative move cost and a treatment effect" );
    }
    if( const auto used = options.get<sol::optional<sol::table>>( "used_up_item" ) ) {
        const std::string id = used->get<std::string>( "id" );
        if( id.empty() ) {
            throw std::invalid_argument( "healing used-up item requires an id" );
        }
        treatment.used_up_item_id = itype_id( id );
        treatment.used_up_item_quantity = item_option_int( used->get_or<std::int64_t>( "quantity", 1 ),
            "healing used-up item quantity" );
        treatment.used_up_item_charges = item_option_int( used->get_or<std::int64_t>( "charges", 1 ),
            "healing used-up item charges" );
        if( const auto flags = used->get<sol::optional<sol::table>>( "flags" ) ) {
            const std::size_t count = require_dense_array( *flags, "healing used-up item flags", 0 );
            for( std::size_t i = 1; i <= count; ++i ) {
                treatment.used_up_item_flags.emplace( flags->raw_get<std::string>( i ) );
            }
        }
    }
    def.healing.emplace( std::move( treatment ) );
}

void item_cast_spell( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const sol::table &options )
{
    require_building_handle( token, def, "item" );
    def.spell_use.emplace( read_spell_action( options ) );
}

void item_cast_spell_on_expiry( const std::shared_ptr<owner_token> &token,
                                item_definition_data &def, const sol::table &options )
{
    require_building_handle( token, def, "item" );
    def.expiry_action.emplace<cast_spell_actor>( read_spell_action( options ) );
}

void item_play_instrument( const std::shared_ptr<owner_token> &token, item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.play_instrument = true;
}

void item_assemble_ammo_belt( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def, const std::string &belt )
{
    require_building_handle( token, def, "item" );
    if( belt.empty() ) {
        throw std::invalid_argument( "ammo belt assembly requires the resulting item id" );
    }
    def.assembled_belt = itype_id( belt );
}

void item_transform_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_transform_action action = read_item_transform_action( options );
    if( action.minimum_age ) {
        def.delayed_transform_use = std::move( action );
    } else {
        def.transform_use = std::move( action );
    }
}

void item_transform_into( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const sol::table &result )
{
    require_building_handle( token, def, "item" );
    item_transformation transformation = read_item_transformation( result );
    if( transformation.target.is_empty() ) {
        throw std::invalid_argument( "an automatic item transformation requires a specific target" );
    }
    def.transform_result = std::move( transformation );
}

void item_activate_effects( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::activation_data value;
    value.message = read_singular_text( options["message"], {}, "item activation message" );
    value.move_cost = options.get_or<std::int64_t>( "move_cost", 100 );
    const sol::table effects = options.get<sol::table>( "effects" );
    const std::size_t count = require_dense_array( effects, "item activation effects", 1 );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::table effect = effects.get<sol::table>( index );
        value.effects.push_back( {
            effect.get<std::string>( "id" ),
            effect.get_or<std::int64_t>( "duration_turns", 0 ),
            effect.get_or<std::int64_t>( "intensity", 0 ),
            effect.get_or( "permanent", false )
        } );
    }
    const sol::object dots_object = options.raw_get<sol::object>( "damage_over_time" );
    if( dots_object.valid() && dots_object.get_type() != sol::type::nil ) {
        if( dots_object.get_type() != sol::type::table ) {
            throw std::invalid_argument( "item activation damage_over_time must be an array table" );
        }
        const sol::table dots = dots_object.as<sol::table>();
        const std::size_t dot_count = require_dense_array( dots, "item activation damage_over_time", 1 );
        for( std::size_t index = 1; index <= dot_count; ++index ) {
            const sol::object entry_object = dots.raw_get<sol::object>( index );
            if( entry_object.get_type() != sol::type::table ) {
                throw std::invalid_argument( "item activation damage_over_time entry must be a table" );
            }
            const sol::table dot = entry_object.as<sol::table>();
            item_definition_data::activation_damage_over_time_data dot_data;
            dot_data.damage_type = dot.get_or( "damage_type", std::string() );
            dot_data.duration_turns = dot.get_or<std::int64_t>( "duration_turns", 0 );
            dot_data.amount = dot.get_or( "amount", 0.0 );
            const sol::object bps_object = dot.raw_get<sol::object>( "bodyparts" );
            if( !bps_object.valid() || bps_object.get_type() != sol::type::table ) {
                throw std::invalid_argument( "item activation damage_over_time bodyparts must be an array table" );
            }
            const sol::table bodyparts = bps_object.as<sol::table>();
            const std::size_t bp_count = require_dense_array(
                                             bodyparts, "item activation damage_over_time bodyparts", 1 );
            dot_data.bodyparts.reserve( bp_count );
            for( std::size_t bp_index = 1; bp_index <= bp_count; ++bp_index ) {
                dot_data.bodyparts.push_back( bodyparts.get<std::string>( bp_index ) );
            }
            value.damage_over_time.push_back( std::move( dot_data ) );
        }
    }
    def.activation = std::move( value );
}

void item_ammo_pocket( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                       const std::string &ammo, const std::int64_t capacity )
{
    require_building_handle( token, def, "item" );
    if( ammo.empty() || capacity <= 0 || capacity > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument( "ammo pocket requires an ammunition type and positive native capacity" );
    }
    def.ammo_pocket[ammo] = capacity;
}

void item_passive_enchantment( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def, const std::string &id )
{
    require_building_handle( token, def, "item" );
    if( id.empty() ) {
        throw std::invalid_argument( "item passive enchantment id cannot be empty" );
    }
    def.passive_enchantments.push_back( id );
}

void item_teach_spells( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                        const sol::table &spells )
{
    require_building_handle( token, def, "item" );
    const std::size_t count = require_dense_array( spells, "learnable spells", 1 );
    std::vector<std::string> ids;
    ids.reserve( count );
    for( std::size_t index = 1; index <= count; ++index ) {
        ids.push_back( spells.raw_get<std::string>( index ) );
    }
    def.learned_spells = std::move( ids );
}

void item_martial_arts_manual( const std::shared_ptr<owner_token> &token,
                               item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.martial_arts_manual = true;
}

void item_clear_use_actions( const std::shared_ptr<owner_token> &token, item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.clear_use_actions = true;
    def.deploy_appliance.clear();
    def.reveal_map.reset();
    def.healing.reset();
    def.use_message.reset();
    def.cable_link.reset();
    def.monster_deployment.reset();
    def.trap_placement.reset();
    def.fire_starting.reset();
    def.capture_on_use = false;
    def.play_instrument = false;
    def.spell_use.reset();
    def.assembled_belt = itype_id();
    def.transform_use.reset();
    def.delayed_transform_use.reset();
    def.native_use_actions.clear();
    def.learned_spells.clear();
    def.martial_arts_manual = false;
    def.use_handler.clear();
    def.use_action_id.clear();
    def.use_ammo_scale.reset();
    def.use_label = {};
    def.use_description.reset();
}

void item_on_use( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                  const std::string &handler, const sol::optional<sol::object> &label,
                  const sol::optional<sol::object> &description,
                  const sol::optional<sol::table> &options )
{
    require_building_handle( token, def, "item" );
    if( handler.empty() ) {
        throw std::runtime_error( "item use handler id cannot be empty" );
    }
    authored_text parsed_label = label ?
                                 read_singular_text( *label, handler, "item use label" ) :
                                 authored_text{ handler, std::nullopt };
    std::optional<authored_text> parsed_description;
    if( description ) {
        parsed_description = read_singular_text( *description, "", "item use description" );
    }
    std::string action_id;
    std::optional<int> ammo_scale;
    if( options ) {
        if( const auto id = options->get<sol::optional<std::string>>( "id" ) ) {
            if( id->empty() || id->size() > 128 ||
                id->find_first_not_of( "abcdefghijklmnopqrstuvwxyz0123456789_:" ) != std::string::npos ) {
                throw std::invalid_argument( "invalid Lua item use action id" );
            }
            action_id = *id;
        }
        ammo_scale = read_nonnegative_item_int( *options, "ammo_scale" );
    }
    def.use_handler = handler;
    def.use_action_id = std::move( action_id );
    def.use_ammo_scale = ammo_scale;
    def.use_label = std::move( parsed_label );
    def.use_description = std::move( parsed_description );
}

void item_on_consume( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                      const std::string &handler_id )
{
    require_building_handle( token, def, "item" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "item consumption handler id cannot be empty" );
    }
    def.consume_handler = handler_id;
}

void item_clear_tick_actions( const std::shared_ptr<owner_token> &token,
                              item_definition_data &def )
{
    require_building_handle( token, def, "item" );
    def.clear_tick_actions = true;
    def.tick_handler.clear();
    def.native_tick_actions.clear();
    def.tick_transform.reset();
    def.tick_sound.reset();
    def.tick_music.reset();
}

void item_native_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                          const std::string &action )
{
    require_building_handle( token, def, "item" );
    if( !Item_factory::has_parameterless_iuse( action ) ) {
        throw std::invalid_argument( "unknown native item tick action '" + action + "'" );
    }
    def.native_tick_actions.insert( action );
}

void item_native_on_expiry( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                            const std::string &action )
{
    require_building_handle( token, def, "item" );
    if( !Item_factory::has_parameterless_iuse( action ) ) {
        throw std::invalid_argument( "unknown native item expiry action '" + action + "'" );
    }
    def.expiry_action.emplace<std::string>( action );
}

void item_transform_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                             const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_transform_action action = read_item_transform_action( options );
    if( action.set_timer || action.minimum_age ) {
        throw std::invalid_argument( "item tick transformations do not offer interactive choices or delays" );
    }
    def.tick_transform = std::move( action );
}

void item_sound_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::tick_sound_data data;
    sound_iuse &actor = data.actor;
    actor.sound_volume = item_option_int( options.get_or<std::int64_t>( "volume", 0 ),
                                          "tick sound volume" );
    actor.sound_type = io::string_to_enum<sounds::sound_t>(
                           options.get_or( "kind", std::string( "alarm" ) ) );
    actor.sound_id = options.get_or( "sound_id", std::string( "misc" ) );
    actor.sound_variant = options.get_or( "sound_variant", std::string( "default" ) );
    data.message = read_text_option( options, "message", {}, "item tick sound" );
    actor.sound_message = data.message.native();
    def.tick_sound.emplace( std::move( data ) );
}

void item_music_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                         const sol::table &options )
{
    require_building_handle( token, def, "item" );
    item_definition_data::tick_music_data data;
    musical_instrument_actor &actor = data.actor;
    actor.volume = item_option_int( options.get<std::int64_t>( "volume" ), "instrument volume" );
    actor.fun = item_option_int( options.get<std::int64_t>( "fun" ), "instrument fun" );
    actor.fun_bonus = item_option_int( options.get_or<std::int64_t>( "fun_bonus", 0 ),
                                       "instrument fun bonus" );
    actor.speed_penalty = item_option_int( options.get_or<std::int64_t>( "speed_penalty", 10 ),
                                           "instrument speed penalty" );
    const int interval = item_option_int( options.get<std::int64_t>( "description_interval_turns" ),
                                          "instrument description interval" );
    if( interval <= 0 ) {
        throw std::invalid_argument( "instrument description interval must be positive" );
    }
    actor.description_frequency = time_duration::from_turns( interval );
    const auto read_descriptions = [&options]( const char *key, auto & authored, auto & messages ) {
        if( const auto list = options.get<sol::optional<sol::table>>( key ) ) {
            const std::size_t count = require_dense_array( *list, key, 0 );
            for( std::size_t i = 1; i <= count; ++i ) {
                authored.push_back( read_singular_text( list->raw_get<sol::object>( i ), {}, key ) );
                messages.push_back( authored.back().native() );
            }
        }
    };
    read_descriptions( "player_descriptions", data.player_text, actor.player_descriptions );
    read_descriptions( "npc_descriptions", data.npc_text, actor.npc_descriptions );
    def.tick_music.emplace( std::move( data ) );
}

void item_on_tick( const std::shared_ptr<owner_token> &token, item_definition_data &def,
                   const std::string &handler_id )
{
    require_building_handle( token, def, "item" );
    if( handler_id.empty() ) {
        throw std::runtime_error( "item tick handler id cannot be empty" );
    }
    def.tick_handler = handler_id;
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM
