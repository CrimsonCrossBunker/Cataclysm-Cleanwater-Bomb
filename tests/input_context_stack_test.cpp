#include <memory>

#include "cata_catch.h"
#include "legacy_frontends/input/input_context.h"

TEST_CASE( "input_context_activation_preserves_later_contexts", "[input]" )
{
    input_context_stack_impl stack;
    input_context menu( "MAIN_MENU" );
    input_context tab( "CHARACTER_CREATION" );
    auto menu_handle = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    auto activation = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    auto tab_handle = std::make_shared<input_context_handle>( input_context_handle{ &tab } );
    stack.push( menu_handle );
    stack.push( activation );
    stack.push( tab_handle );
    REQUIRE( stack.back() == &tab );

    // A persistent context may have been created while the menu was active.
    // Ending that activation must remove its own entry, not the newer context.
    stack.remove( activation );
    CHECK( stack.back() == &tab );
    tab_handle.reset();
    CHECK( stack.back() == &menu );
    menu_handle.reset();
    CHECK( stack.back() == nullptr );
}

TEST_CASE( "gameplay_default_mode_stays_on_top_across_wait_polls", "[input]" )
{
    input_context_stack_impl stack;
    std::shared_ptr<input_context_handle> menu_handle;
    input_context menu( "MAIN_MENU" );
    menu_handle = std::make_shared<input_context_handle>( input_context_handle{ &menu } );
    stack.push( menu_handle );
    // Destroying the menu before entering gameplay ensures MAIN_MENU never surfaces during waits.
    menu_handle.reset();

    input_context persistent_default( "DEFAULTMODE" );
    auto persistent_handle =
        std::make_shared<input_context_handle>( input_context_handle{ &persistent_default } );
    stack.push( persistent_handle );
    REQUIRE( stack.back() == &persistent_default );

    {
        input_context poll_default( "DEFAULTMODE" );
        auto poll_handle =
            std::make_shared<input_context_handle>( input_context_handle{ &poll_default } );
        stack.push( poll_handle );
        CHECK( stack.back() == &poll_default );
        stack.remove( poll_handle );
    }
    CHECK( stack.back() == &persistent_default );

    {
        input_context modal( "YESNO" );
        auto modal_handle =
            std::make_shared<input_context_handle>( input_context_handle{ &modal } );
        stack.push( modal_handle );
        CHECK( stack.back() == &modal );
        stack.remove( modal_handle );
    }
    CHECK( stack.back() == &persistent_default );

#if defined(__ANDROID__) || defined(TILES)
    input_context global_default( "DEFAULTMODE" );
    input_context::scoped_activation active_default( global_default );
    REQUIRE( input_context::input_context_stack.back() == &global_default );
    {
        input_context poll_ctxt( "DEFAULTMODE" );
        CHECK( input_context::input_context_stack.back() == &poll_ctxt );
    }
    CHECK( input_context::input_context_stack.back() == &global_default );
    {
        input_context yesno_ctxt( "YESNO" );
        CHECK( input_context::input_context_stack.back() == &yesno_ctxt );
    }
    CHECK( input_context::input_context_stack.back() == &global_default );
#endif
}
