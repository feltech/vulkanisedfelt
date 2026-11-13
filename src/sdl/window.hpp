// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/window.hpp
 *
 * Deferred SDL window creation with main-owned lifetime.
 */
#pragma once

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

#include <SDL_video.h>
#include <fnfelt/monad/reader_io.hpp>
#include <fnfelt/monad/state_io.hpp>
#include <immer/box.hpp>

#include "./resources.hpp"
#include "./window_types.hpp"
#include "detail/main_thread.hpp"
#include "detail/window.hpp"

namespace vulkandemo::sdl
{
/** Deferred SDL window creation with main-owned lifetime. */
namespace sdl_create_window
{
/** Owned state and commands needed to acquire an SDL window. */
template <class TState>
concept state = std::same_as<TState, std::remove_cvref_t<TState>> &&
    requires(TState const & execution_state,
             char const * title,
             int position,
             int size,
             Uint32 flags,
             SDL_Window * window)
{
    typename TState::value_type;
    typename TState::memory_policy;
    requires(
        std::same_as<
            TState,
            immer::box<typename TState::value_type, typename TState::memory_policy>>);
    requires std::copyable<typename TState::value_type>;
    requires sdl::detail::main_thread_environment<typename TState::value_type>;
    {execution_state.get().sdl_resources}->std::same_as<SdlResources const &>;
    {execution_state.update(std::identity{})}->std::same_as<TState>;
    {execution_state.get().api.get().sdl_create_window(
         title, position, position, size, size, flags)}
        ->std::same_as<SDL_Window *>;
    {execution_state.get().api.get().sdl_destroy_window(window)}->std::same_as<void>;
};

/**
 * Plans creation of a centered window after video initialization.
 *
 * The immutable state box retains window ownership in sdl_resources.
 * Keep a state snapshot alive until borrowed window users finish; the borrowed
 * API and serviced main context must outlive every resource owner.
 *
 * @tparam TState Owned execution state.
 * @param options Owned title, dimensions and SDL flags.
 * @return StateIO producing a borrowed window or an owned SDL failure.
 */
template <state TState>
[[nodiscard]] constexpr auto create_state_io(WindowOptions options = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    namespace state_io = fnfelt::monad::state_io;

    // Action providing main-thread window-acquisition IO.
    auto create_window = std::bind_front(detail::reader_io_action<TState>, std::move(options));

    // Read-only acquisition provides an owner before StateIO retains it in a new snapshot.
    auto acquire_window =
        reader_io::create<"sdl_create_window"_ss, TState>(std::move(create_window));
    auto lifted_window = state_io::lift<TState>(std::move(acquire_window));
    auto retain_window = state_io::store<"retain_sdl_window"_ss>(
        std::move(lifted_window), detail::store_window<TState>);

    return state_io::transform<"sdl_window_view"_ss>(
        std::move(retain_window), detail::window_handle);
}
}  // namespace sdl_create_window
}  // namespace vulkandemo::sdl
