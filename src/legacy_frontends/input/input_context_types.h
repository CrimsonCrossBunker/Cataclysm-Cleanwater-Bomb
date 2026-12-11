#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_TYPES_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_TYPES_H

#include <list>
#include <memory>
#include <set>
#include <vector>

#include "domains/systems/input_enums.h"

class input_context;
struct input_event;

struct input_context_handle {
    input_context *cxtx;
};

class input_context_stack_impl
{
    public:
        input_context *back();
        void pop();
        void remove( const std::shared_ptr<input_context_handle> &context );
        void push( std::shared_ptr<input_context_handle> const &context );

    private:
        std::list<std::weak_ptr<input_context_handle>> stack;
        input_context *reap();
};

class hotkey_queue
{
    public:
        // ctxt is only used for determining hotkey input type
        // use input_context::first_unassigned_hotkey() instead to skip assigned actions
        input_event first( const input_context &ctxt ) const;
        // use input_context::next_unassigned_hotkey() instead to skip assigned actions
        input_event next( const input_event &prev ) const;

        /**
         * In keychar mode:
         *   a-z, A-Z
         * In keycode mode:
         *   a-z, shift a-z
         */
        static const hotkey_queue &alphabets();

        /**
         * In keychar mode:
         *   1-0, a-z, A-Z
         * In keycode mode:
         *   1-0, a-z, shift 1-0, shift a-z
         */
        static const hotkey_queue &alpha_digits();

    private:
        std::vector<int> codes_keychar;
        std::vector<int> codes_keycode;
        std::vector<std::set<keymod_t>> modifiers_keycode;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_TYPES_H
