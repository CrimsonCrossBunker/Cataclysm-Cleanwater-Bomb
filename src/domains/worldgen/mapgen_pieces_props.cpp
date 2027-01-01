#include "domains/worldgen/mapgen_internal.h"

#include <string>
#include <string_view>
#include <vector>

#include "domains/worldgen/city.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/systems/generic_factory.h"
#include "domains/map/mapdata.h"
#include "domains/missions/mission.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/text_snippets.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"

static const furn_str_id furn_f_sign( "f_sign" );

bool ccb::internal::mapgen_split::is_valid_helper( const faction_id &id )
{
    return npc_factions::is_valid( id );
}

ret_val<void> jmapgen_piece_with_has_vehicle_collision::has_vehicle_collision(
    const mapgendata &dat,
    const tripoint_rel_ms &p ) const
{
    const optional_vpart_position &vp = dat.m.veh_at( tripoint_bub_ms( p.x(), p.y(),
                                        dat.zlevel() + p.z() ) );
    if( vp.has_value() ) {
        return ret_val<void>::make_failure( vp.value().vehicle().disp_name() );
    } else {
        return ret_val<void>::make_success();
    }
}

namespace
{

/**
 * Places fields on the map.
 */
class jmapgen_field : public jmapgen_piece
{
    public:
        mapgen_value<field_type_id> ftype;
        std::vector<int> intensities;
        time_duration age;
        int chance;
        bool remove;
        jmapgen_field( const JsonObject &jsi, std::string_view/*context*/ ) :
            ftype( jsi.get_member( "field" ) )
            , age( time_duration::from_turns( jsi.get_int( "age", 0 ) ) )
            , chance( jsi.get_int( "chance", 100 ) )
            , remove( jsi.get_bool( "remove", false ) ) {
            if( jsi.has_array( "intensity" ) ) {
                for( JsonValue jv : jsi.get_array( "intensity" ) ) {
                    intensities.push_back( jv.get_int() );
                }
            }
            if( intensities.empty() ) {
                intensities.push_back( jsi.get_int( "intensity", 1 ) );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            field_type_id chosen_id = ftype.get( dat );
            if( chosen_id.id().is_null() ) {
                return;
            }
            if( remove ) {
                if( ccb::sim::random::ratio( dat.m.world(),  chance, 100 ) ) {
                    dat.m.remove_field( tripoint_bub_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                                         dat.zlevel() + z.get( dat.m.world() ) ), chosen_id );
                }
            } else {
                if( ccb::sim::random::ratio( dat.m.world(),  chance, 100 ) ) {
                    dat.m.add_field( tripoint_bub_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                                      dat.zlevel() + z.get( dat.m.world() ) ), chosen_id,
                                     random_entry( dat.m.world(),  intensities ), age );
                }
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            ftype.check( oter_name, parameters );
        }
};

/**
 * Place ownership area
 */
class jmapgen_faction : public jmapgen_piece
{
    public:
        mapgen_value<faction_id> id;
        jmapgen_faction( const JsonObject &jsi, std::string_view/*context*/ )
            : id( jsi.get_member( "id" ) ) {
        }
        explicit jmapgen_faction( const faction_id &owner ) : id( owner ) {}
        mapgen_phase phase() const override {
            return mapgen_phase::faction_ownership;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y,
                    const jmapgen_int &/*z*/,
                    const std::string &/*context*/ ) const override {
            faction_id chosen_id = id.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            dat.m.apply_faction_ownership( point_bub_ms( x.val, y.val ), point_bub_ms( x.valmax, y.valmax ),
                                           chosen_id );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            id.check( oter_name, parameters );
        }
};

/**
 * Place a sign with some text.
 */
class jmapgen_sign : public jmapgen_piece_with_has_vehicle_collision
{
    private:
        furn_id sign_furniture;
    public:
        translation signage;
        std::string snippet;
        jmapgen_sign( const JsonObject &jsi, std::string_view/*context*/ ) :
            snippet( jsi.get_string( "snippet", "" ) ) {
            jsi.read( "signage", signage );
            optional( jsi, false, "furniture", sign_furniture, furn_f_sign );
            if( signage.empty() && snippet.empty() ) {
                jsi.throw_error( "jmapgen_sign: needs either signage or snippet" );
            }
            if( !sign_furniture->has_flag( ter_furn_flag::TFLAG_SIGN ) ) {
                jsi.throw_error( "jmapgen_sign: specified furniture needs SIGN flag" );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            dat.m.furn_set( r, furn_str_id::NULL_ID() );
            dat.m.furn_set( r, sign_furniture );

            std::string signtext;

            if( !snippet.empty() ) {
                signtext = SNIPPET.random_from_category( snippet,
                           dat.m.world() ).value_or( translation() ).translated();
            } else if( !signage.empty() ) {
                signtext = signage.translated();
            }
            if( !signtext.empty() ) {
                std::string cityname = "illegible city name";
                tripoint_abs_sm abs_sub = dat.m.get_abs_sub();
                if( dat.m.world() != nullptr && dat.m.world()->overmaps() != nullptr ) {
                    const city *c = dat.m.world()->overmaps()->closest_city( abs_sub ).city;
                    if( c != nullptr ) {
                        cityname = c->name;
                    }
                }
                signtext = apply_all_tags( signtext, cityname, dat.m.world() );
            }
            dat.m.set_signage( r, signtext );
        }
        std::string apply_all_tags( std::string signtext, const std::string &cityname,
                                    const ccb::sim::WorldRuntime *const world = nullptr ) const {
            signtext = SNIPPET.expand( signtext, world );
            replace_city_tag( signtext, cityname );
            return signtext;
        }
};

/**
 * Place graffiti with some text or a snippet.
 */
class jmapgen_graffiti : public jmapgen_piece
{
    public:
        translation text;
        std::string snippet;
        jmapgen_graffiti( const JsonObject &jsi, std::string_view/*context*/ ) :
            snippet( jsi.get_string( "snippet", "" ) ) {
            jsi.read( "text", text );
            if( text.empty() && snippet.empty() ) {
                jsi.throw_error( "jmapgen_graffiti: needs either text or snippet" );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );

            std::string graffiti;

            if( !snippet.empty() ) {
                graffiti = SNIPPET.random_from_category( snippet,
                           dat.m.world() ).value_or( translation() ).translated();
            } else if( !text.empty() ) {
                graffiti = text.translated();
            }
            if( !graffiti.empty() ) {
                std::string cityname = "illegible city name";
                tripoint_abs_sm abs_sub = dat.m.get_abs_sub();
                if( dat.m.world() != nullptr && dat.m.world()->overmaps() != nullptr ) {
                    const city *c = dat.m.world()->overmaps()->closest_city( abs_sub ).city;
                    if( c != nullptr ) {
                        cityname = c->name;
                    }
                }
                graffiti = apply_all_tags( graffiti, cityname, dat.m.world() );
            }
            dat.m.set_graffiti( r, graffiti );
        }
        std::string apply_all_tags( std::string graffiti, const std::string &cityname,
                                    const ccb::sim::WorldRuntime *const world = nullptr ) const {
            graffiti = SNIPPET.expand( graffiti, world );
            replace_city_tag( graffiti, cityname );
            return graffiti;
        }
};

/**
 * Place a computer (console) with given stats and effects.
 */
class jmapgen_computer : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        translation name;
        translation access_denied;
        int security;
        std::vector<computer_option> options;
        std::vector<computer_failure> failures;
        std::vector<std::string> chat_topics;
        bool target;
        bool dialogue_on_access = false;
        std::string lua_access_mod;
        std::string lua_access_handler;
        jmapgen_computer( const JsonObject &jsi, std::string_view/*context*/ ) {
            jsi.read( "name", name );
            jsi.read( "access_denied", access_denied );
            security = jsi.get_int( "security", 0 );
            target = jsi.get_bool( "target", false );
            if( const auto open = jsi.get_member_opt( "//ccb_lua_computer_dialogue" ) ) {
                if( open->has_source_file() ) {
                    open->throw_error( "terminal access metadata is reserved for ordered Lua definitions" );
                }
                dialogue_on_access = open->get_bool();
            }
            if( const auto handler = jsi.get_member_opt( "//ccb_lua_computer_access_handler" ) ) {
                if( handler->has_source_file() ) {
                    handler->throw_error( "terminal access metadata is reserved for ordered Lua definitions" );
                }
                lua_access_handler = handler->get_string();
            }
            if( const auto mod = jsi.get_member_opt( "//ccb_lua_computer_mod" ) ) {
                if( mod->has_source_file() ) {
                    mod->throw_error( "terminal access metadata is reserved for ordered Lua definitions" );
                }
                lua_access_mod = mod->get_string();
            }
            if( jsi.has_array( "options" ) ) {
                for( JsonObject jo : jsi.get_array( "options" ) ) {
                    options.emplace_back( computer_option::from_json( jo ) );
                }
            }
            if( jsi.has_array( "failures" ) ) {
                for( JsonObject jo : jsi.get_array( "failures" ) ) {
                    failures.emplace_back( computer_failure::from_json( jo ) );
                }
            }
            if( jsi.has_array( "eocs" ) ) {
                static_cast<void>( jsi.get_array( "eocs" ) );
            }
            if( jsi.has_array( "chat_topics" ) ) {
                for( const std::string &topic : jsi.get_string_array( "chat_topics" ) ) {
                    chat_topics.emplace_back( topic );
                }
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            dat.m.furn_set( r, ccb::internal::mapgen_split::furn_f_console );
            computer *cpu = dat.m.add_computer( r, name.translated(), security );
            cpu->dialogue_on_access = dialogue_on_access;
            if( !lua_access_mod.empty() && !lua_access_handler.empty() ) {
                cpu->set_platform_access_handler( lua_access_mod, lua_access_handler );
            }
            for( const computer_option &opt : options ) {
                cpu->add_option( opt );
            }
            for( const computer_failure &opt : failures ) {
                cpu->add_failure( opt );
            }
            if( target && dat.mission() ) {
                cpu->set_mission( dat.mission()->get_id() );
            }
            for( const std::string &chat_topic : chat_topics ) {
                cpu->add_chat_topic( chat_topic );
            }
            if( !access_denied.empty() ) {
                cpu->set_access_denied_msg( access_denied.translated() );
            }
        }
};

/**
 * Place a zone
 */
class jmapgen_zone : public jmapgen_piece
{
    public:
        mapgen_value<zone_type_id> zone_type;
        mapgen_value<faction_id> faction;
        std::string name;
        std::string filter;
        jmapgen_zone( const JsonObject &jsi, std::string_view/*context*/ )
            : zone_type( jsi.get_member( "type" ) )
            , faction( jsi.get_member( "faction" ) ) {
            if( jsi.has_string( "name" ) ) {
                name = jsi.get_string( "name" );
            }
            if( jsi.has_string( "filter" ) ) {
                filter = jsi.get_string( "filter" );
            }
        }
        mapgen_phase phase() const override {
            return mapgen_phase::zones;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            zone_type_id chosen_zone_type = zone_type.get( dat );
            faction_id chosen_faction = faction.get( dat );
            const tripoint_abs_ms start = dat.m.get_abs( tripoint_bub_ms( int( x.val ), int( y.val ),
                                          dat.zlevel() + z.get( dat.m.world() ) ) );
            const tripoint_abs_ms end = dat.m.get_abs( tripoint_bub_ms( int( x.valmax ), int( y.valmax ),
                                        dat.zlevel() + z.get( dat.m.world() ) ) );
            mapgen_place_zone( start, end, chosen_zone_type, chosen_faction, name, filter, &dat.m );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            zone_type.check( oter_name, parameters );
            faction.check( oter_name, parameters );
        }
};

/**
 * Place a variable
 */
class jmapgen_variable : public jmapgen_piece
{
    public:
        std::string name;
        jmapgen_variable( const JsonObject &jsi, std::string_view /*context*/ ) {
            name = jsi.get_string( "name" );
        }
        mapgen_phase phase() const override {
            return mapgen_phase::zones;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            if( dat.m.world() != nullptr ) {
                ccb::internal::mapgen_split::queued_points[name] =
                    dat.m.get_abs( tripoint_bub_ms( int( x.val ), int( y.val ),
                                                    dat.zlevel() + z.get( dat.m.world() ) ) );
            }
        }
};

} // namespace

namespace ccb::internal::mapgen_split
{

void load_prop_object( jmapgen_objects &objects, const JsonObject &jo,
                       const std::string &member_name, const std::string &context )
{
    if( member_name == "place_fields" ) {
        objects.load_objects<jmapgen_field>( jo, member_name, context );
    } else if( member_name == "place_signs" ) {
        objects.load_objects<jmapgen_sign>( jo, member_name, context );
    } else if( member_name == "place_computers" ) {
        objects.load_objects<jmapgen_computer>( jo, member_name, context );
    } else if( member_name == "place_graffiti" ) {
        objects.load_objects<jmapgen_graffiti>( jo, member_name, context );
    } else if( member_name == "place_zones" ) {
        objects.load_objects<jmapgen_zone>( jo, member_name, context );
    } else if( member_name == "place_variables" ) {
        objects.load_objects<jmapgen_variable>( jo, member_name, context );
    } else if( member_name == "faction_owner" ) {
        objects.load_objects<jmapgen_faction>( jo, member_name, context );
    }
}

void load_prop_palette( mapgen_palette &pal, const JsonObject &jo,
                        const std::string &member_name, const std::string &context )
{
    if( member_name == "fields" ) {
        pal.load_place_mapings<jmapgen_field>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "signs" ) {
        pal.load_place_mapings<jmapgen_sign>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "computers" ) {
        pal.load_place_mapings<jmapgen_computer>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "graffiti" ) {
        pal.load_place_mapings<jmapgen_graffiti>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "zones" ) {
        pal.load_place_mapings<jmapgen_zone>( jo, member_name, pal.format_placings, context );
    }
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_faction( const faction_id &owner )
{
    return make_shared_fast<jmapgen_faction>( owner );
}

} // namespace ccb::internal::mapgen_split
