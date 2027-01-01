#include "legacy_frontends/render25d/render25d_options.h"

#include <string>

#include "domains/systems/options.h"
#include "domains/systems/translations.h"

namespace render25d
{

void register_options( options_manager &mgr )
{
    mgr.add_option_group( "graphics", options_manager::Group( "render25d_opts",
                          to_translation( "2.5D modern lighting options" ),
                          to_translation( "Display options for the SDL3 GPU 2D+ / pseudo-2.5D modern lighting renderer on orthogonal tilesets." ) ),
    [&]( const std::string & page_id ) {
        mgr.add( "RENDER25D_MODERN", page_id,
                 to_translation( "Modern 2.5D lighting renderer" ),
                 to_translation( "Render orthogonal 2D tilesets through the SDL3 GPU HDR 2.5D lighting pipeline.  Requires GPU renderer; falls back to classic 2D tiles on isometric tilesets or when unavailable." ),
                 false, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_SHADOWS", page_id,
                 to_translation( "2.5D dynamic soft shadows" ),
                 to_translation( "Enable 2D DDA sun and point-light soft shadows and contact AO in the 2.5D renderer." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_BLOOM", page_id,
                 to_translation( "2.5D HDR Bloom" ),
                 to_translation( "Enable multi-level HDR Bloom halos on emissive props, fires, and visor/reactor surfaces." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_WATER", page_id,
                 to_translation( "2.5D water reflections and ripples" ),
                 to_translation( "Enable animated water surface reflections and rain/movement ripples in the 2.5D renderer." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_PARTICLES", page_id,
                 to_translation( "2.5D GPU particles and shockwaves" ),
                 to_translation( "Enable GPU-driven sparks, embers, dust motes, and impact shockwaves in the 2.5D renderer." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_HD2D", page_id,
                 to_translation( "HD-2D 3D perspective camera" ),
                 to_translation( "Enable tilted perspective, 3D extruded walls/cabinets/vehicles, standing pixel billboards, and hardware depth buffer." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_PITCH", page_id,
                 to_translation( "HD-2D camera pitch angle" ),
                 to_translation( "Camera tilt angle in degrees (35 = dramatic diorama, 60 = steeper tactical view)." ),
                 35, 60, 40, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_SSAO", page_id,
                 to_translation( "HD-2D depth contact shadows (SSAO)" ),
                 to_translation( "Enable screen-space depth ambient occlusion under walls, vehicles, cabinets, and characters." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_DOF", page_id,
                 to_translation( "HD-2D tilt-shift depth of field" ),
                 to_translation( "Enable miniature diorama focus blur at far and near screen edges in HD-2D mode." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_TERRAIN_HEIGHT", page_id,
                 to_translation( "HD-2D terrain heightfield" ),
                 to_translation( "Deform outdoor ground, cliffs, riverbeds, and attached objects using North America elevation data." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_FAR_TERRAIN", page_id,
                 to_translation( "HD-2D distant LOD terrain" ),
                 to_translation( "Render multi-ring LOD terrain chunks beyond the active tile window using elevation and overmap biome data." ),
                 true, options_manager::COPT_CURSES_HIDE );
        mgr.add( "RENDER25D_DEBUG", page_id,
                 to_translation( "2.5D debug visualization" ),
                 to_translation( "Show intermediate buffer debug overlays for the 2.5D modern lighting renderer." ),
                 false, options_manager::COPT_CURSES_HIDE );

        mgr.get_option( "RENDER25D_MODERN" ).setPrerequisite( "USE_TILES" );
        mgr.get_option( "RENDER25D_HD2D" ).setPrerequisite( "RENDER25D_MODERN" );
        mgr.get_option( "RENDER25D_PITCH" ).setPrerequisite( "RENDER25D_HD2D" );
        mgr.get_option( "RENDER25D_SSAO" ).setPrerequisite( "RENDER25D_HD2D" );
        mgr.get_option( "RENDER25D_DOF" ).setPrerequisite( "RENDER25D_HD2D" );
        mgr.get_option( "RENDER25D_TERRAIN_HEIGHT" ).setPrerequisite( "RENDER25D_HD2D" );
        mgr.get_option( "RENDER25D_FAR_TERRAIN" ).setPrerequisite( "RENDER25D_HD2D" );
        mgr.get_option( "RENDER25D_SHADOWS" ).setPrerequisite( "RENDER25D_MODERN" );
        mgr.get_option( "RENDER25D_BLOOM" ).setPrerequisite( "RENDER25D_MODERN" );
        mgr.get_option( "RENDER25D_WATER" ).setPrerequisite( "RENDER25D_MODERN" );
        mgr.get_option( "RENDER25D_PARTICLES" ).setPrerequisite( "RENDER25D_MODERN" );
        mgr.get_option( "RENDER25D_DEBUG" ).setPrerequisite( "RENDER25D_MODERN" );
    } );
}

} // namespace render25d
