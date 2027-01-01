#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_surface_rock.h"

#include <memory>
#include <string>

void mapbuffer::deserialize( const JsonArray &ja )
{
    for( JsonObject submap_json : ja ) {
        JsonArray coordinates = submap_json.get_array( "coordinates" );
        const tripoint_abs_sm submap_coordinates{
            coordinates.next_int(), coordinates.next_int(), coordinates.next_int()
        };
        // A renderer read may have loaded the serialized members of this quad
        // before the simulation asks to reconstruct one of its uniform submaps.
        if( submaps.count( submap_coordinates ) != 0 ) {
            submap_json.allow_omitted_members();
            continue;
        }
        submap_json.bind_world( world() );
        std::unique_ptr<submap> sm = std::make_unique<submap>();
        int version = 0;
        // We have to read version first because the iteration order of json members is undefined.
        if( submap_json.has_int( "version" ) ) {
            version = submap_json.get_int( "version" );
        }
        sm->mark_dirty();
        sm->invalidate_actualize_feature_mask();
        sm->ensure_nonuniform();
        for( JsonMember submap_member : submap_json ) {
            const std::string_view submap_member_name = submap_member.name_view();
            if( submap_member_name != "coordinates" && submap_member_name != "version" ) {
                sm->load( submap_member, submap_member_name, version );
            }
        }

        north_america::repair_legacy_surface_rocks( world(), *sm, submap_coordinates );
        if( !add_submap( submap_coordinates, sm ) ) {
            DebugLog( D_ERROR, D_MAP ) << "submap " << submap_coordinates.to_string() <<
                                       " was already loaded";
        }
    }
}
