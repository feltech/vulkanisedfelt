// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/detail/event.hpp
 *
 * Main-thread event polling and ownership of SDL payloads.
 */
#pragma once

#include <functional>
#include <optional>
#include <type_traits>
#include <utility>

#include <SDL_events.h>
#include <fnfelt/monad/io.hpp>

#include "../../execution/main_thread.hpp"
#include "../event_types.hpp"
#include "../managed_text.hpp"
#include "../window_id_types.hpp"

namespace vulkandemo::sdl::detail
{
/**
 * Identifies known SDL events whose active payload contains no pointers.
 *
 * @param type Native event type.
 * @return Whether its complete payload can be retained by value.
 */
auto has_pointer_free_payload(Uint32 type) noexcept -> bool;

/**
 * Adopts owned native payloads and snapshots all other supported event data.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed SDL implementation alive through returned text ownership.
 * @param native Retrieved native event whose text ownership is transferred.
 * @return Owned event snapshot.
 */
template <class TApi>
auto own_event(std::reference_wrapper<TApi> api, SDL_Event native) -> event
{
    switch (native.type)
    {
        case SDL_DROPFILE:
        case SDL_DROPTEXT:
        case SDL_DROPBEGIN:
        case SDL_DROPCOMPLETE:
            return DropEvent{
                static_cast<SDL_EventType>(native.type),
                native.drop.timestamp,
                window_id{native.drop.windowID},
                make_text_ptr(native.drop.file, api.get())};
        case SDL_TEXTEDITING_EXT:
            return ExtendedTextEditingEvent{
                native.editExt.timestamp,
                window_id{native.editExt.windowID},
                native.editExt.start,
                native.editExt.length,
                make_text_ptr(native.editExt.text, api.get())};
        default:
            if (has_pointer_free_payload(native.type))
            {
                return NativeEvent{native};
            }
            return UnsupportedEvent{native.type, native.common.timestamp};
    }
}
}  // namespace vulkandemo::sdl::detail

namespace vulkandemo::sdl::sdl_poll_event
{
/** Internal main-thread actions for single-event polling. */
namespace detail
{
/**
 * Retrieves and owns one event on main.
 *
 * SDL event processing must remain initialized throughout execution.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed SDL implementation alive through returned text ownership.
 * @return One owned event, or an empty optional when no event is pending.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api)
    -> std::optional<event> pre(execution::is_main_thread())
{
    SDL_Event native{};
    int status = api.get().sdl_poll_event(&native);
    contract_assert(status == 0 || status == 1);
    if (status == 0)
    {
        return std::nullopt;
    }
    return sdl::detail::own_event(api, native);
}

/**
 * Provides single-event polling on main.
 *
 * @tparam TEnvironment Execution environment type.
 * @param execution_environment Borrowed commands and serviced main context.
 * @return IO providing an optional owned event.
 */
template <class TEnvironment>
constexpr auto reader_io_action(TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Action providing one owned event from SDL's global queue.
    auto poll_event = std::bind_front(io_action<api_type>, execution_environment.api);

    // IO providing an optional event from SDL's main thread.
    return io::on<"sdl_poll_event_on_main"_ss>(
        execution_environment.main_context, io::create<"sdl_poll_event"_ss>(std::move(poll_event)));
}
}  // namespace detail
}  // namespace vulkandemo::sdl::sdl_poll_event
