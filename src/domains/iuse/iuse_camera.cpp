#include "domains/vehicles/radio_car_control.h"
#include "sim/world/choice_session.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const efftype_id effect_blind( "blind" );
static const efftype_id effect_ridden( "ridden" );
static const itype_id itype_efile_photos( "efile_photos" );
static const species_id species_HALLUCINATION( "HALLUCINATION" );

using namespace ccb::internal::iuse_split;

static void collect_camera_figures_and_env(
    map &here, const tripoint_bub_ms &aim_point, const tripoint_bub_ms &camera_pos,
    const units::volume min_visible_volume,
    std::vector<monster *> &monster_vec, std::vector<Character *> &character_vec,
    std::unordered_set<tripoint_bub_ms> &ignored_points,
    std::unordered_set<const vehicle *> &vehicles_recorded,
    std::unordered_map<std::string, std::string> &description_figures_appearance,
    std::vector<std::pair<std::string, std::string>> &description_figures_status,
    bool &need_store_weather, int &outside_tiles_num, int &total_tiles_num )
{
    if( here.world() == nullptr || here.world()->creatures() == nullptr ) {
        throw std::logic_error( "collect_camera_figures_and_env requires WorldRuntime creatures" );
    }
    const int dist = rl_dist( camera_pos, aim_point );
    const tripoint_range<tripoint_bub_ms> bounds = here.points_in_radius( aim_point, 2 );
    creature_tracker &creatures = *here.world()->creatures();
    Character &viewer = here.world()->player();

    for( const tripoint_bub_ms &current : bounds ) {
        if( !here.sees( camera_pos, current, dist + 3 ) ) {
            continue;
        }
        monster *const mon = creatures.creature_at<monster>( current, false );
        Character *guy = creatures.creature_at<Character>( current );

        total_tiles_num++;
        if( here.is_outside( current ) ) {
            need_store_weather = true;
            outside_tiles_num++;
        }
        if( !guy && !mon ) {
            continue;
        }

        std::string figure_appearance;
        std::string figure_name;
        std::string pose;
        std::string pronoun_gender;
        Creature *creature;
        if( mon && mon->has_effect( effect_ridden ) ) {
            guy = &here.world()->u();
            description_figures_appearance[mon->name()] = "\"" + mon->type->get_description() + "\"";
        }
        if( guy ) {
            if( guy->is_hallucination() ) {
                continue;
            }
            pose = guy->is_crouching() ? _( "sits" ) : _( "stands" );
            const std::vector<std::string> vec = ccb::domains::character::short_description_parts( *( guy ) );
            figure_appearance = string_join( vec, "\n\n" );
            figure_name = guy->get_name();
            pronoun_gender = guy->identity().male ? _( "He" ) : _( "She" );
            creature = guy;
            character_vec.push_back( guy );
        } else {
            if( mon->is_hallucination() || mon->type->in_species( species_HALLUCINATION ) ) {
                continue;
            }
            pose = _( "stands" );
            figure_appearance = "\"" + mon->type->get_description() + "\"";
            figure_name = mon->name();
            pronoun_gender = pgettext( "Pronoun", "It" );
            creature = mon;
            monster_vec.push_back( mon );
        }

        const std::string figure_effects = effects_description_for_creature( here, creature, pose,
                                           pronoun_gender );
        description_figures_appearance[figure_name] = figure_appearance;

        object_names_collection obj_collection = enumerate_objects_around_point( here, viewer, current,
                1, aim_point, 2,
                camera_pos, min_visible_volume, true, ignored_points, vehicles_recorded );
        std::string figure_text = pose + obj_collection.figure_text;
        if( !figure_effects.empty() ) {
            figure_text += " " + figure_effects;
        }
        if( !obj_collection.obj_nearby_text.empty() ) {
            figure_text += " " + obj_collection.obj_nearby_text;
        }
        auto name_text_pair = std::pair<std::string, std::string>( figure_name, figure_text );
        if( current == aim_point ) {
            description_figures_status.insert( description_figures_status.begin(), name_text_pair );
        } else {
            description_figures_status.push_back( name_text_pair );
        }
    }
}

static void append_photo_background_and_meta(
    map &here, const tripoint_bub_ms &aim_point, const object_names_collection &obj_coll,
    const std::unordered_map<std::string, std::string> &description_figures_appearance,
    const bool need_store_weather, const int outside_tiles_num, const int total_tiles_num,
    const std::string &timestamp, std::string &photo_text )
{
    auto num_of = []( const std::unordered_map<std::string, int> &m ) -> int {
        int ret = 0;
        for( const auto &it : m )
        {
            ret += it.second;
        }
        return ret;
    };

    if( !obj_coll.items.empty() ) {
        std::string obj_list = enumerate_as_string( obj_coll.items.begin(), obj_coll.items.end(),
                               format_object_pair_article );
        photo_text += "\n\n" + string_format( n_gettext( "There is something lying on the ground: %s.",
                                              "There are some things lying on the ground: %s.", num_of( obj_coll.items ) ), obj_list );
    }
    if( !obj_coll.furniture.empty() ) {
        std::string obj_list = enumerate_as_string( obj_coll.furniture.begin(), obj_coll.furniture.end(),
                               format_object_pair_article );
        photo_text += "\n\n" + string_format( n_gettext( "Something is visible in the background: %s.",
                                              "Some objects are visible in the background: %s.", num_of( obj_coll.furniture ) ), obj_list );
    }
    if( !obj_coll.vehicles.empty() ) {
        std::string obj_list = enumerate_as_string( obj_coll.vehicles.begin(), obj_coll.vehicles.end(),
                               format_object_pair_no_article );
        photo_text += "\n\n" + string_format( n_gettext( "There is %s parked in the background.",
                                              "There are %s parked in the background.", num_of( obj_coll.vehicles ) ), obj_list );
    }
    if( !obj_coll.terrain.empty() ) {
        std::string obj_list = enumerate_as_string( obj_coll.terrain.begin(), obj_coll.terrain.end(),
                               format_object_pair_article );
        photo_text += "\n\n" + string_format( n_gettext( "There is %s in the background.",
                                              "There are %s in the background.", num_of( obj_coll.terrain ) ), obj_list );
    }

    if( here.world() == nullptr || here.world()->overmaps() == nullptr ) {
        throw std::logic_error( "append_photo_background_and_meta requires WorldRuntime overmaps" );
    }
    tripoint_abs_omt omp( coords::project_to<coords::omt>( here.get_abs( aim_point ) ) );
    overmapbuffer &omb = *here.world()->overmaps();
    const oter_id &cur_ter = omb.ter( omp );
    om_vision_level vision = omb.seen( omp );
    std::string overmap_desc = string_format( _( "In the background you can see a %s." ),
                               colorize( cur_ter->get_name( vision ), cur_ter->get_color( vision ) ) );
    if( outside_tiles_num == total_tiles_num ) {
        photo_text += _( "\n\nThis photo was taken <color_dark_gray>outside</color>." );
    } else if( outside_tiles_num == 0 ) {
        photo_text += _( "\n\nThis photo was taken <color_dark_gray>inside</color>." );
        overmap_desc += _( " interior" );
    } else if( outside_tiles_num < total_tiles_num / 2.0 ) {
        photo_text += _( "\n\nThis photo was taken mostly <color_dark_gray>inside</color>,"
                         " but <color_dark_gray>outside</color> can be seen." );
        overmap_desc += _( " interior" );
    } else {
        photo_text += _( "\n\nThis photo was taken mostly <color_dark_gray>outside</color>,"
                         " but <color_dark_gray>inside</color> can be seen." );
    }
    photo_text += "\n" + overmap_desc + ".";

    if( here.get_abs_sub().z() >= 0 && need_store_weather ) {
        photo_text += "\n\n";
        if( is_dawn( here.world(), calendar::now( here.world() ) ) ) {
            photo_text += _( "It is <color_yellow>sunrise</color>. " );
        } else if( is_dusk( here.world(), calendar::now( here.world() ) ) ) {
            photo_text += _( "It is <color_light_red>sunset</color>. " );
        } else if( is_night( here.world(), calendar::now( here.world() ) ) ) {
            photo_text += _( "It is <color_dark_gray>night</color>. " );
        } else {
            photo_text += _( "It is day. " );
        }
        if( here.world()->weather() == nullptr ) {
            throw std::logic_error( "append_photo_background_and_meta requires WorldRuntime weather" );
        }
        photo_text += string_format( _( "The weather is %s." ),
                                     colorize( here.world()->weather()->weather_id->name,
                                               here.world()->weather()->weather_id->color ) );
    }

    for( const auto &figure : description_figures_appearance ) {
        photo_text += "\n\n" + string_format( _( "%s appearance:" ),
                                              colorize( figure.first, c_light_blue ) ) + "\n" + figure.second;
    }
    photo_text += "\n\n" + string_format( pgettext( "Date", "The photo was taken on %s." ),
                                          colorize( timestamp, c_light_blue ) );
}

static item::extended_photo_def photo_def_for_camera_point( map &here,
        const tripoint_bub_ms &aim_point,
        const tripoint_bub_ms &camera_pos,
        std::vector<monster *> &monster_vec, std::vector<Character *> &character_vec )
{
    const units::volume min_visible_volume = 490_ml;
    std::unordered_set<tripoint_bub_ms> ignored_points;
    std::unordered_set<const vehicle *> vehicles_recorded;
    std::unordered_map<std::string, std::string> description_figures_appearance;
    std::vector<std::pair<std::string, std::string>> description_figures_status;

    const std::string timestamp = to_string( here.world(), time_point( calendar::now( here.world() ) ) );
    item::extended_photo_def photo;
    bool need_store_weather = false;
    int outside_tiles_num = 0;
    int total_tiles_num = 0;

    if( here.world() == nullptr ) {
        throw std::logic_error( "photo_def_for_camera_point requires bound WorldRuntime" );
    }
    const Character &viewer = here.world()->player();
    collect_camera_figures_and_env( here, aim_point, camera_pos, min_visible_volume,
                                    monster_vec, character_vec, ignored_points, vehicles_recorded,
                                    description_figures_appearance, description_figures_status,
                                    need_store_weather, outside_tiles_num, total_tiles_num );

    object_names_collection obj_coll = enumerate_objects_around_point( here, viewer, aim_point, 2,
                                       aim_point, 2,
                                       camera_pos, min_visible_volume, false, ignored_points, vehicles_recorded );

    const auto map_deincrement_or_erase = []( std::unordered_map<std::string, int> &obj_map,
    const std::string & key ) {
        if( obj_map.find( key ) != obj_map.end() ) {
            obj_map[key]--;
            if( obj_map[key] <= 0 ) {
                obj_map.erase( key );
            }
        }
    };

    std::string photo_text = _( "This is a photo of " );
    bool found_item_aim_point;
    std::string furn_desc = colorized_feature_description_at( here, viewer, aim_point,
        found_item_aim_point, 0_ml );
    const item item = get_top_item_at_point( here, aim_point, 0_ml );
    const std::string trap_name = colorized_trap_name_at( here, viewer, aim_point );
    std::string ter_name = colorized_ter_name_flags_at( here, aim_point, {}, {} );
    const std::string field_desc = colorized_field_description_at( here, aim_point );

    const bool found_vehicle_aim_point = here.veh_at( aim_point ).has_value();
    const bool found_furniture_aim_point = !furn_desc.empty();
    if( !found_furniture_aim_point ) {
        found_item_aim_point = !item.is_null();
    }

    const ter_id &ter_aim = here.ter( aim_point );
    const furn_id &furn_aim = here.furn( aim_point );

    if( !description_figures_status.empty() ) {
        std::string names = enumerate_as_string( description_figures_status.begin(),
            description_figures_status.end(),
        []( const std::pair<std::string, std::string> &it ) {
            return colorize( it.first, c_light_blue );
        } );
        photo.name = names;
        photo_text += names + ".";
        for( const auto &figure_status : description_figures_status ) {
            photo_text += "\n\n" + colorize( figure_status.first, c_light_blue )
                          + " " + figure_status.second;
        }
    } else if( found_vehicle_aim_point ) {
        const optional_vpart_position veh_part_pos = here.veh_at( aim_point );
        const std::string veh_name = colorize( veh_part_pos->vehicle().disp_name(), c_light_blue );
        photo.name = veh_name;
        photo_text += veh_name + ".";
        map_deincrement_or_erase( obj_coll.vehicles, veh_name );
    } else if( found_furniture_aim_point || found_item_aim_point ) {
        std::string item_name = colorized_item_name( item, &viewer );
        if( found_furniture_aim_point ) {
            furn_desc = trap_name + furn_desc + field_desc;
            photo.name = furn_desc;
            photo_text += photo.name + ".";
            map_deincrement_or_erase( obj_coll.furniture, furn_desc );
        } else if( found_item_aim_point ) {
            item_name = trap_name + item_name + field_desc;
            photo.name = item_name;
            photo_text += item_name + ". " + string_format( _( "It lies on the %s." ), ter_name );
            map_deincrement_or_erase( obj_coll.items, item_name );
        }
        if( found_furniture_aim_point && !furn_aim->description.empty() ) {
            photo_text += "\n\n" + colorize( furn_aim->name(), c_yellow ) + ":\n" + furn_aim->description;
        }
        if( found_item_aim_point ) {
            photo_text += "\n\n" + item_name + ":\n" + colorized_item_description( item, here.world() );
        }
    } else {
        ter_name = trap_name + ter_name + field_desc;
        photo.name = ter_name;
        photo_text += photo.name + ".";
        map_deincrement_or_erase( obj_coll.terrain, ter_name );
        map_deincrement_or_erase( obj_coll.furniture, ter_name );
        if( !ter_aim->description.empty() ) {
            photo_text += "\n\n" + photo.name + ":\n" + ter_aim->description;
        }
    }

    append_photo_background_and_meta( here, aim_point, obj_coll, description_figures_appearance,
                                      need_store_weather, outside_tiles_num, total_tiles_num,
                                      timestamp, photo_text );
    photo.description = photo_text;
    return photo;
}

static void item_save_monsters( Character &p, item &it, const std::vector<monster *> &monster_vec,
                                const int photo_quality )
{
    std::string monster_photos = it.get_var( "CAMERA_MONSTER_PHOTOS" );
    if( monster_photos.empty() ) {
        monster_photos = ",";
    }

    for( monster * const &monster_p : monster_vec ) {
        const std::string mtype = monster_p->type->id.str();
        const std::string name = monster_p->name();

        // position of <monster type string>
        const size_t mon_str_pos = monster_photos.find( "," + mtype + "," );

        // monster gets recorded by the character, add to known types
        ccb::domains::character::set_knows_creature_type( p,  monster_p->type->id );

        if( mon_str_pos == std::string::npos ) { // new monster
            monster_photos += string_format( "%s,%d,", mtype, photo_quality );
        } else { // replace quality character, if new photo is better
            const size_t quality_num_pos = mon_str_pos + mtype.size() + 2;
            const size_t next_comma = monster_photos.find( ',', quality_num_pos );
            const int old_quality =
                get_quality_from_string( monster_photos.substr( quality_num_pos, next_comma - quality_num_pos ) );

            if( photo_quality > old_quality ) {
                const std::string quality_s = string_format( "%d", photo_quality );
                cata_assert( quality_s.size() == 1 );
                monster_photos[quality_num_pos] = quality_s.front();
            }
            if( !p.is_blind() ) {
                if( photo_quality > old_quality ) {
                    p.add_msg_if_player( m_good, _( "The quality of %s image is better than the previous one." ),
                                         colorize( name, c_light_blue ) );
                } else if( old_quality == 5 ) {
                    p.add_msg_if_player( _( "The quality of the stored %s image is already maximally detailed." ),
                                         colorize( name, c_light_blue ) );
                } else {
                    p.add_msg_if_player( m_bad, _( "But the quality of %s image is worse than the previous one." ),
                                         colorize( name, c_light_blue ) );
                }
            }
        }
    }
    it.set_var( "CAMERA_MONSTER_PHOTOS", monster_photos );
}

static void finalize_camera_photo_shot( map &here, Character *p, item *edevice_photos,
                                        const tripoint_bub_ms &trajectory_point,
                                        const int dist, const int photo_quality )
{
    std::vector<item::extended_photo_def> extended_photos;
    std::vector<monster *> monster_vec;
    std::vector<Character *> character_vec;
    item::extended_photo_def photo = photo_def_for_camera_point( here, trajectory_point, p->pos_bub(),
                                     monster_vec, character_vec );
    photo.quality = photo_quality;

    try {
        ccb::domains::items::read_extended_photos( *( edevice_photos ), extended_photos,
                "CAMERA_EXTENDED_PHOTOS", false );
        extended_photos.push_back( photo );
        ccb::domains::items::write_extended_photos( *( edevice_photos ), extended_photos,
                "CAMERA_EXTENDED_PHOTOS" );
    } catch( const JsonError &e ) {
        debugmsg( "Error when adding new photo (loaded photos = %i): %s", extended_photos.size(),
                  e.c_str() );
    }

    const bool selfie = std::find( character_vec.begin(), character_vec.end(), p ) != character_vec.end();
    if( selfie ) {
        p->add_msg_if_player( _( "You took a selfie." ) );
    } else {
        if( p->is_blind() ) {
            p->add_msg_if_player( _( "You took a photo of %s." ), photo.name );
        } else {
            p->add_msg_if_player( _( "You took a photo of %1$s. It is %2$s." ), photo.name,
                                  photo_quality_name( photo_quality ) );
        }
        std::vector<std::string> blinded_names;
        for( monster * const &monster_p : monster_vec ) {
            if( dist < 4 && ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  dist + 2 ) &&
                monster_p->has_flag( mon_flag_SEES ) ) {
                monster_p->add_effect( effect_blind,
                                       ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  5_turns, 10_turns ) );
                blinded_names.push_back( monster_p->name() );
            }
        }
        for( Character * const &character_p : character_vec ) {
            if( dist < 4 && ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  dist + 2 ) &&
                !character_p->is_blind() ) {
                character_p->add_effect( effect_blind,
                                         ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  5_turns, 10_turns ) );
                blinded_names.push_back( character_p->get_name() );
            }
        }
        if( !blinded_names.empty() ) {
            p->add_msg_if_player( _( "%s looks blinded." ), enumerate_as_string( blinded_names.begin(),
            blinded_names.end(), []( const std::string & it ) {
                return colorize( it, c_light_blue );
            } ) );
        }
    }
    if( !monster_vec.empty() ) {
        item_save_monsters( *p, *edevice_photos, monster_vec, photo_quality );
    }
}

static std::optional<int> take_camera_photo( Character *p, item *it, item *edevice_photos,
        const bool room_for_photo )
{
    if( edevice_photos == nullptr && !room_for_photo ) {
        p->add_msg_if_player( _( "Your camera cannot hold any more photos." ) );
        return std::nullopt;
    }
    const ccb::protocol::ChoiceAnswer *const aim_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::target_coord( "iuse::camera_aim", _( "Aim camera where?" ) ) );
    if( !aim_ans || aim_ans->cancelled || !aim_ans->target_coord ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }
    if( edevice_photos == nullptr ) {
        item new_photos( itype_efile_photos );
        it->get_contents().insert_item( new_photos, pocket_type::E_FILE_STORAGE );
        edevice_photos = ccb::domains::items::get_photo_gallery( *( it ) );
    }

    map &here = target_map( p );
    if( here.world()->creatures() == nullptr ) {
        throw std::logic_error( "take_camera_photo requires WorldRuntime creatures" );
    }
    creature_tracker &creatures = *here.world()->creatures();
    tripoint_bub_ms aim_point = here.get_bub( tripoint_abs_ms(
                                    aim_ans->target_coord->x, aim_ans->target_coord->y, aim_ans->target_coord->z ) );
    bool incorrect_focus = false;
    tripoint_range<tripoint_bub_ms> aim_bounds = here.points_in_radius( aim_point, 2 );
    std::vector<tripoint_bub_ms> trajectory = line_to( p->pos_bub(), aim_point, 0, 0 );
    trajectory.push_back( aim_point );

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( _( "You press the trigger on you %s, but nothing happens." ), it->tname() );
        return std::nullopt;
    }

    p->mod_moves( -to_moves<int>( 1_seconds ) * 0.5 );
    sounds::sound( p->world(), p->pos_bub(), 8, sounds::sound_t::activity, _( "Click." ), true,
                   "tool", "camera_shutter" );

    for( std::vector<tripoint_bub_ms>::iterator point_it = trajectory.begin();
         point_it != trajectory.end(); ++point_it ) {
        const tripoint_bub_ms trajectory_point = *point_it;
        if( point_it != trajectory.end() ) {
            const tripoint_bub_ms next_point = *( point_it + 1 );
            if( !here.sees( p->pos_bub(), next_point, rl_dist( p->pos_bub(), next_point ) + 3 ) ) {
                p->add_msg_if_player( _( "You have the wrong camera focus." ) );
                incorrect_focus = true;
                aim_point = trajectory_point;
                aim_bounds = here.points_in_radius( trajectory_point, 2 );
            }
        }

        monster *const mon = creatures.creature_at<monster>( trajectory_point, true );
        Character *const guy = creatures.creature_at<Character>( trajectory_point );
        if( !mon && !guy && trajectory_point != aim_point ) {
            continue;
        }

        const int dist = rl_dist( p->pos_bub(), trajectory_point );
        const int camera_bonus = it->has_flag( flag_CAMERA_PRO ) ? 10 : 0;
        int photo_quality = std::clamp( 20 - ccb::sim::random::range( ( p != nullptr ? p->world() :
                                        nullptr ),  dist, dist * 2 ) * 2 +
                                        ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  camera_bonus / 2, camera_bonus ),
                                        0, 5 );
        if( p->is_blind() ) {
            photo_quality /= 2;
        }

        if( mon ) {
            monster &z = *mon;
            if( trajectory_point != aim_point && ( z.type->size <= creature_size::small ||
                                                   z.is_hallucination() ||
                                                   z.type->in_species( species_HALLUCINATION ) ) ) {
                continue;
            }
            if( !aim_bounds.is_point_inside( trajectory_point ) ) {
                p->add_msg_if_player( m_warning, _( "A %s got in the way of your photo." ), z.name() );
                incorrect_focus = true;
            } else if( trajectory_point != aim_point ) {
                continue;
            }
            if( trajectory_point == aim_point && ( z.is_hallucination() ||
                                                   z.type->in_species( species_HALLUCINATION ) ) ) {
                p->add_msg_if_player( _( "Strange… there's nothing in the center of this picture?" ) );
            }
        } else if( guy ) {
            if( trajectory_point == aim_point && guy->is_hallucination() ) {
                p->add_msg_if_player( _( "Strange… %s isn't visible on the picture?" ), guy->get_name() );
            } else if( !aim_bounds.is_point_inside( trajectory_point ) ) {
                p->add_msg_if_player( m_warning, _( "%s got in the way of your photo." ), guy->get_name() );
                incorrect_focus = true;
            } else if( trajectory_point != aim_point ) {
                continue;
            }
        }
        if( incorrect_focus ) {
            photo_quality = photo_quality == 0 ? 0 : photo_quality - 1;
        }
        finalize_camera_photo_shot( here, p, edevice_photos, trajectory_point, dist, photo_quality );
        return 1;
    }
    return 1;
}

std::optional<int> iuse::camera( Character *p, item *it, const tripoint_bub_ms & )
{
    enum { c_shot, c_view };
    if( !p ) {
        debugmsg( "%s called action camera that requires character but no character is present",
                  it->typeId().str() );
        return std::nullopt;
    }

    const bool room_for_photo = ccb::domains::items::remaining_ememory( *( it ) ) >=
                                itype_efile_photos->ememory_size;
    item *edevice_photos = ccb::domains::items::get_photo_gallery( *( it ) );
    const bool has_photos = edevice_photos != nullptr;
    const std::string view_label = has_photos ? _( "View photos" ) : _( "No photos in memory" );
    std::vector<ccb::protocol::ChoiceOption> cam_options = {
        { "take_photo", _( "Take a photo" ), true },
        { "view_photos", view_label, has_photos },
    };
    const ccb::protocol::ChoiceAnswer *const cam_ans = ccb::sim::ChoiceSession::query_active(
        p->world(),
        ccb::protocol::ChoiceSpec::select_one(
            "iuse::camera", _( "What to do with camera?" ), std::move( cam_options ) ) );
    int choice = ( cam_ans && !cam_ans->cancelled && cam_ans->selected_index )
                 ? *cam_ans->selected_index : -1;
    if( choice != c_shot && !( choice == c_view && has_photos ) ) {
        choice = -1;
    }
    if( choice < 0 ) {
        return std::nullopt;
    }
    if( c_shot == choice ) {
        return take_camera_photo( p, it, edevice_photos, room_for_photo );
    }
    if( c_view == choice ) {
        view_photos( p, edevice_photos, p->pos_bub() );
        return 1;
    }
    return 1;
}

