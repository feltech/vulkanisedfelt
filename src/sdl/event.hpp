// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/event.hpp
 *
 * Deferred single-event polling on SDL's main thread.
 */
#pragma once

#include <concepts>

#include <SDL_events.h>
#include <fnfelt/monad/reader_io.hpp>
#include <libfork/core/ext/context.hpp>

#include "../backend/detail/api.hpp"
#include "detail/event.hpp"

namespace vulkandemo::sdl
{
/** Deferred single-event polling on SDL's main thread. */
namespace sdl_poll_event
{
/** Commands and main-thread dispatch needed to own a polled event. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment, SDL_Event * output, void * memory)
{
    {execution_environment.main_context}->std::convertible_to<lf::worker_context *>;
    {execution_environment.api.get().sdl_poll_event(output)}->std::same_as<int>;
    {execution_environment.api.get().sdl_free(memory)}->std::same_as<void>;
};

/**
 * Plans retrieval of one owned event from the global SDL queue.
 *
 * Pointer-free events retain their native payloads. SDL text allocations are shared
 * without copying; the borrowed API must outlive every returned text owner.
 * System, application-user and unknown event payloads are represented by metadata
 * only and are never adopted or freed. Polling does not drain or discard later events.
 * SDL event processing must remain initialized throughout execution.
 *
 * @tparam TEnvironment Execution capabilities.
 * @return Reusable ReaderIO providing an event, or an empty optional for an empty queue.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing an owned snapshot without consuming the rest of the queue.
    return reader_io::create<"sdl_poll_event"_ss, TEnvironment>(
        detail::reader_io_action<TEnvironment>);
}
}  // namespace sdl_poll_event
}  // namespace vulkandemo::sdl
