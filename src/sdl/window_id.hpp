// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file sdl/window_id.hpp
 *
 * Deferred discovery of SDL window identifiers.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <SDL_video.h>
#include <fnfelt/monad/reader_io.hpp>

#include "./managed_handles_types.hpp"
#include "detail/main_thread.hpp"
#include "detail/window_id.hpp"

namespace vulkandemo::sdl
{
/** Deferred discovery of SDL window identifiers. */
namespace sdl_get_window_id
{
/** Commands and main-thread dispatch needed to identify a window. */
template <class TEnvironment>
concept environment = sdl::detail::main_thread_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment, SDL_Window * window)
{
    {execution_environment.api.get().sdl_get_window_id(window)}->std::same_as<Uint32>;
};

/**
 * Plans discovery of the retained window's identifier on main.
 *
 * The borrowed API and serviced main context must outlive execution and cleanup.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param window Nonempty SDL window owner.
 * @return Reusable ReaderIO providing its identifier or an owned SDL failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(window_ptr window)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing the window-identifier query with retained ownership.
    auto get_window_id = std::bind_front(detail::reader_io_action<TEnvironment>, std::move(window));

    // ReaderIO providing the identifier from SDL's main thread.
    return reader_io::create<"sdl_get_window_id"_ss, TEnvironment>(std::move(get_window_id));
}
}  // namespace sdl_get_window_id
}  // namespace vulkandemo::sdl
