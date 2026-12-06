#pragma once
#ifndef CATA_SRC_FRAGMENT_CLOUD_H
#define CATA_SRC_FRAGMENT_CLOUD_H

enum class quadrant : int;
/*
 * fragment_cloud represents the density and velocity of fragments passing through a square.
 */
struct fragment_cloud {
    fragment_cloud() : velocity( 0.0 ), density( 0.0 ) {}
    explicit fragment_cloud( float initial_value ) : velocity( initial_value ),
        density( initial_value ) {}
    fragment_cloud( float initial_velocity, float initial_density,
                    float frag_mass = 0.0001f, float frag_area = 0.00001f )
        : velocity( initial_velocity ), density( initial_density ),
          fragment_mass( frag_mass ), fragment_area( frag_area ) {
    }
    fragment_cloud &operator=( const float &value );
    bool operator==( const fragment_cloud &that ) const;
    /* Velocity is in m/sec. */
    float velocity;
    /* Density is a fuzzy count of number of fragments per cubic meter (one square). */
    float density;
    /* Fragment parameters carried on the originating cloud for shrapnel_calc. */
    float fragment_mass = 0.0001f;
    float fragment_area = 0.00001f;
};
bool operator<( const fragment_cloud &us, const fragment_cloud &them );

fragment_cloud shrapnel_calc( const fragment_cloud &initial,
                              const fragment_cloud &cloud,
                              const int &distance );
bool shrapnel_check( const fragment_cloud &cloud, const fragment_cloud &intensity );
void update_fragment_cloud( fragment_cloud &update, const fragment_cloud &new_value, quadrant );
fragment_cloud accumulate_fragment_cloud( const fragment_cloud &cumulative_cloud,
        const fragment_cloud &current_cloud,
        const int &distance );

#endif // CATA_SRC_FRAGMENT_CLOUD_H
