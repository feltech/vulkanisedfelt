// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/video.hpp
 *
 * Deferred main-thread SDL video initialization.
 */
#pragma once

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

#include <SDL.h>
#include <fnfelt/monad/reader_io.hpp>
#include <fnfelt/monad/state_io.hpp>
#include <immer/box.hpp>

#include "./resources.hpp"
#include "detail/main_thread.hpp"
#include "detail/video.hpp"

namespace vulkandemo::sdl
{
/** Deferred main-thread SDL video initialization. */
namespace sdl_initialize_video
{
/** Owned state and commands needed to acquire SDL video. */
template <class TState>
concept state = std::same_as<TState, std::remove_cvref_t<TState>> &&
    requires(TState const & execution_state, Uint32 flags)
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
    {execution_state.get().api.get().sdl_init_sub_system(flags)}->std::same_as<int>;
    {execution_state.get().api.get().sdl_quit_sub_system(flags)}->std::same_as<void>;
};

/**
 * Plans video initialization with ownership retained in updated state.
 *
 * The immutable state box borrows api and supplies main_context and sdl_resources.
 * The API and serviced context must outlive every resource owner.
 *
 * @tparam TState Owned execution state.
 * @return StateIO completing initialization or producing an owned SDL failure.
 */
template <state TState>
[[nodiscard]] constexpr auto create_state_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    namespace state_io = fnfelt::monad::state_io;

    // Read-only acquisition provides an owner before StateIO retains it in a new snapshot.
    auto acquire_video =
        reader_io::create<"sdl_initialize_video"_ss, TState>(detail::reader_io_action<TState>);
    auto lifted_video = state_io::lift<TState>(std::move(acquire_video));
    auto retain_video = state_io::store<"retain_sdl_video"_ss>(
        std::move(lifted_video), detail::store_video<TState>);

    // State already retains the owner; discard the extra value before subsequent work.
    return state_io::transform<"sdl_video_initialized"_ss>(
        std::move(retain_video), [](auto const &) {});
}
}  // namespace sdl_initialize_video
}  // namespace vulkandemo::sdl
