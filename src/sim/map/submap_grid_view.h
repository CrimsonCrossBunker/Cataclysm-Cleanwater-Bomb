#pragma once
#ifndef CATA_SRC_SIM_MAP_SUBMAP_GRID_VIEW_H
#define CATA_SRC_SIM_MAP_SUBMAP_GRID_VIEW_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ccb::sim
{

/**
 * Pure L1 submap pointer grid view shared by `map` and composition wrappers
 * (`tinymap`, `smallmap`, `fake_map`). Stores grid dimensions, origin coordinates,
 * bounds checks, and z-fastest nonant indexing without depending on legacy headers.
 */
template<typename SubmapT>
class SubmapGridView
{
    public:
        SubmapGridView() = default;

        SubmapGridView( int mapsize, bool zlevels, int min_z, int max_z, int seex, int seey )
            : mapsize_( mapsize ),
              half_mapsize_( mapsize / 2 ),
              zlevels_( zlevels ),
              min_z_( min_z ),
              max_z_( max_z ),
              seex_( seex ),
              seey_( seey ),
              layer_count_( zlevels ? std::max( 1, max_z - min_z + 1 ) : 1 ),
              tile_width_( std::max( 0, mapsize ) * seex ),
              tile_height_( std::max( 0, mapsize ) * seey ) {
            const std::size_t dim = static_cast<std::size_t>( std::max( 0, mapsize_ ) );
            const std::size_t layers = static_cast<std::size_t>( layer_count_ );
            grid_.assign( dim * dim * layers, nullptr );
        }

        int mapsize() const noexcept {
            return mapsize_;
        }
        int half_mapsize() const noexcept {
            return half_mapsize_;
        }
        bool zlevels() const noexcept {
            return zlevels_;
        }
        int min_z() const noexcept {
            return min_z_;
        }
        int max_z() const noexcept {
            return max_z_;
        }
        int seex() const noexcept {
            return seex_;
        }
        int seey() const noexcept {
            return seey_;
        }
        int layer_count() const noexcept {
            return layer_count_;
        }
        int tile_width() const noexcept {
            return tile_width_;
        }
        int tile_height() const noexcept {
            return tile_height_;
        }
        std::size_t grid_size() const noexcept {
            return grid_.size();
        }

        std::vector<SubmapT *> &raw_grid() noexcept {
            return grid_;
        }
        const std::vector<SubmapT *> &raw_grid() const noexcept {
            return grid_;
        }

        void set_origin( int sx, int sy, int sz ) noexcept {
            abs_sub_x_ = sx;
            abs_sub_y_ = sy;
            abs_sub_z_ = sz;
        }
        int origin_x() const noexcept {
            return abs_sub_x_;
        }
        int origin_y() const noexcept {
            return abs_sub_y_;
        }
        int origin_z() const noexcept {
            return abs_sub_z_;
        }

        bool inbounds_z( int z ) const noexcept {
            return z >= min_z_ && z <= max_z_;
        }
        bool inbounds_tile( int x, int y, int z ) const noexcept {
            return static_cast<unsigned>( x ) < static_cast<unsigned>( tile_width_ ) &&
                   static_cast<unsigned>( y ) < static_cast<unsigned>( tile_height_ ) &&
                   inbounds_z( z );
        }
        bool inbounds_grid( int gx, int gy, int gz ) const noexcept {
            return static_cast<unsigned>( gx ) < static_cast<unsigned>( mapsize_ ) &&
                   static_cast<unsigned>( gy ) < static_cast<unsigned>( mapsize_ ) &&
                   inbounds_z( gz );
        }

        std::size_t index( int gx, int gy, int gz ) const noexcept {
            if( !inbounds_grid( gx, gy, gz ) ) {
                return 0;
            }
            const std::size_t linear_xy =
                static_cast<std::size_t>( gx ) +
                static_cast<std::size_t>( gy ) * static_cast<std::size_t>( mapsize_ );
            if( zlevels_ ) {
                return static_cast<std::size_t>( gz - min_z_ ) +
                       linear_xy * static_cast<std::size_t>( layer_count_ );
            }
            return linear_xy;
        }

        SubmapT *at( std::size_t idx ) noexcept {
            return idx < grid_.size() ? grid_[idx] : nullptr;
        }
        const SubmapT *at( std::size_t idx ) const noexcept {
            return idx < grid_.size() ? grid_[idx] : nullptr;
        }
        bool set( std::size_t idx, SubmapT *ptr ) noexcept {
            if( idx >= grid_.size() || ptr == nullptr ) {
                return false;
            }
            grid_[idx] = ptr;
            return true;
        }

        SubmapT *submap_at_grid( int gx, int gy, int gz ) noexcept {
            if( !inbounds_grid( gx, gy, gz ) ) {
                return nullptr;
            }
            const std::size_t linear_xy =
                static_cast<std::size_t>( gx ) +
                static_cast<std::size_t>( gy ) * static_cast<std::size_t>( mapsize_ );
            const std::size_t idx = zlevels_
                                    ? static_cast<std::size_t>( gz - min_z_ ) +
                                      linear_xy * static_cast<std::size_t>( layer_count_ )
                                    : linear_xy;
            return idx < grid_.size() ? grid_[idx] : nullptr;
        }
        const SubmapT *submap_at_grid( int gx, int gy, int gz ) const noexcept {
            if( !inbounds_grid( gx, gy, gz ) ) {
                return nullptr;
            }
            const std::size_t linear_xy =
                static_cast<std::size_t>( gx ) +
                static_cast<std::size_t>( gy ) * static_cast<std::size_t>( mapsize_ );
            const std::size_t idx = zlevels_
                                    ? static_cast<std::size_t>( gz - min_z_ ) +
                                      linear_xy * static_cast<std::size_t>( layer_count_ )
                                    : linear_xy;
            return idx < grid_.size() ? grid_[idx] : nullptr;
        }

        SubmapT *submap_at_tile( int tx, int ty, int tz ) noexcept {
            if( !inbounds_tile( tx, ty, tz ) ) {
                return nullptr;
            }
            return submap_at_grid( tx / seex_, ty / seey_, tz );
        }
        const SubmapT *submap_at_tile( int tx, int ty, int tz ) const noexcept {
            if( !inbounds_tile( tx, ty, tz ) ) {
                return nullptr;
            }
            return submap_at_grid( tx / seex_, ty / seey_, tz );
        }

        bool has_loaded_submap_tile( int tx, int ty, int tz ) const noexcept {
            return inbounds_tile( tx, ty, tz ) &&
                   ( zlevels_ || tz == abs_sub_z_ ) &&
                   submap_at_tile( tx, ty, tz ) != nullptr;
        }

    private:
        int mapsize_ = 0;
        int half_mapsize_ = 0;
        bool zlevels_ = false;
        int min_z_ = 0;
        int max_z_ = 0;
        int seex_ = 12;
        int seey_ = 12;
        int layer_count_ = 1;
        int tile_width_ = 0;
        int tile_height_ = 0;
        int abs_sub_x_ = 0;
        int abs_sub_y_ = 0;
        int abs_sub_z_ = 0;
        std::vector<SubmapT *> grid_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_MAP_SUBMAP_GRID_VIEW_H
