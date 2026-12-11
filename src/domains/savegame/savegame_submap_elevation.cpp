#include "domains/map/submap.h"

#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"

void submap::store_surface_grades( JsonOut &jsout ) const
{
    if( surface_grades.empty() ) {
        return;
    }
    jsout.member( "surface_grades" );
    jsout.start_array();
    for( const auto &[p, grade] : surface_grades ) {
        jsout.start_array();
        jsout.write( p.x() );
        jsout.write( p.y() );
        jsout.write( grade.centimetres );
        jsout.write( grade.built_at );
        jsout.end_array();
    }
    jsout.end_array();
}

void submap::load_surface_grades( const JsonValue &jv )
{
    const JsonArray grades = jv.get_array();
    for( const JsonArray entry : grades ) {
        if( entry.size() < 4 ) {
            continue;
        }
        const int x = entry.get_int( 0 );
        const int y = entry.get_int( 1 );
        if( x < 0 || x >= SEEX || y < 0 || y >= SEEY ) {
            continue;
        }
        set_grade( point_sm_ms( x, y ), { entry.get_int( 2 ), entry.get_int( 3 ) } );
    }
}
