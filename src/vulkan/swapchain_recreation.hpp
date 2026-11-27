// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain_recreation.hpp
 *
 * Pure swapchain recreation triggers and stateful generation-tracked replacement.
 */
#pragma once

#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

#include <fnfelt/monad/reader_io.hpp>
#include <fnfelt/monad/state_io.hpp>
#include <immer/box.hpp>

#include "../sdl/managed_handles_types.hpp"
#include "./errors.hpp"
#include "./presentation_device_types.hpp"
#include "./submit_and_present_types.hpp"
#include "./swapchain_framebuffers.hpp"
#include "./swapchain_generation_types.hpp"
#include "./swapchain_recreation_types.hpp"
#include "detail/swapchain_recreation.hpp"

namespace vulkandemo::vulkan
{
/**
 * Whether a Vulkan failure indicates an out-of-date swapchain needing recreation.
 *
 * @param failure Native Vulkan failure.
 * @return True when @p failure is `VK_ERROR_OUT_OF_DATE_KHR` from acquisition, presentation or
 * swapchain creation.
 */
[[nodiscard]] auto is_swapchain_out_of_date(VulkanFailure failure) noexcept -> bool;

/**
 * Whether a completed or failed bounded frame requires swapchain recreation before the next
 * frame.
 *
 * @param outcome Bounded frame presentation outcome.
 * @return True for suboptimal completion or out-of-date acquisition/presentation failures.
 */
[[nodiscard]] auto should_recreate_swapchain(completed_presentation_result const & outcome) noexcept
    -> bool;

/** Generation-checked lookup of currently live presentation framebuffers. */
namespace require_live_framebuffers
{
/** Persistent boxed resource state holding swapchain framebuffer generations. */
template <class TState>
concept state = std::same_as<TState, std::remove_cvref_t<TState>> && std::copyable<TState> &&
    requires(TState const & execution_state, SwapchainFramebuffersState next)
{
    typename decltype(execution_state.resources)::value_type;
    typename decltype(execution_state.resources)::memory_policy;
    requires std::same_as<
        decltype(execution_state.resources),
        immer::box<
            typename decltype(execution_state.resources)::value_type,
            typename decltype(execution_state.resources)::memory_policy>>;
    requires std::copyable<typename decltype(execution_state.resources)::value_type>;
    {execution_state.resources.get().swapchain_framebuffers}
        ->std::same_as<SwapchainFramebuffersState const &>;
    requires requires(
        TState mutable_state,
        typename decltype(execution_state.resources)::value_type mutable_resources)
    {
        mutable_resources.swapchain_framebuffers = std::move(next);
        mutable_state.resources = execution_state.resources.update(std::identity{});
    };
};

/**
 * Plans a generation guard that resolves current framebuffers only when @p expected is still live.
 *
 * @tparam TState Persistent state type satisfying `require_live_framebuffers::state`.
 * @param expected Swapchain framebuffer generation required by subsequent operations.
 * @return StateIO providing the live framebuffers or `StaleSwapchainGeneration`.
 */
template <state TState>
[[nodiscard]] constexpr auto create_state_io(swapchain_generation expected)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    namespace state_io = fnfelt::monad::state_io;

    // Action validating that the persistent state's active framebuffers still belong to expected.
    auto check_live = std::bind_front(detail::reader_io_action<TState>, expected);

    // ReaderIO checking generation before lifting into StateIO without modifying state.
    auto read_live =
        reader_io::create<"require_live_framebuffers"_ss, TState>(std::move(check_live));

    // StateIO guarding generation-bound consumers without modifying persistent state.
    return state_io::lift<"require_live_framebuffers"_ss, TState>(std::move(read_live));
}
}  // namespace require_live_framebuffers

/** Stateful generation-tracked creation and replacement of live presentation framebuffers. */
namespace recreate_presentation_framebuffers
{
/** Execution state and commands needed to recreate presentation framebuffers from boxed inputs. */
template <class TState>
concept state = require_live_framebuffers::state<TState> &&
    create_swapchain_framebuffers::environment<TState> && requires(TState const & execution_state)
{
    {execution_state.resources.get().presentation_device}->std::same_as<PresentationDevice const &>;
    {execution_state.resources.get().window}->std::same_as<sdl::window_ptr const &>;
};

/**
 * Plans initial creation or replacement of live presentation framebuffers from persistent state.
 *
 * Reads the retained `presentation_device` and `window` from the boxed resource state, so reuse
 * works cleanly across initial creation, resize, minimize/un-minimize transitions and post-failure
 * retries. Before executing recreation, complete all GPU work using any currently live
 * framebuffers (as established by `clear_and_present::create_reader_io`) and serialize host access
 * to the surface and swapchain.
 *
 * Pre-creation failures and zero drawable extents (`unavailable_extent`) do not invoke
 * `vkCreateSwapchainKHR` and leave any existing live swapchain unretired; zero extents succeed
 * with `SwapchainMinimized`. Once native `vkCreateSwapchainKHR` runs, any previous live
 * framebuffers are retired unconditionally in state (`latest_generation` increments and `live`
 * becomes empty), so a failure at or after creation preserves empty live state and allows a
 * subsequent call to recreate cleanly from `VK_NULL_HANDLE`. When no external snapshot retains
 * the prior bundle, old framebuffers and views destroy before `vkCreateSwapchainKHR` while the
 * prior swapchain is retained through the call and destroyed immediately after; format-unchanged
 * replacements reuse the prior render pass without recreating it.
 *
 * @tparam TState Persistent state type satisfying
 * `recreate_presentation_framebuffers::state`.
 * @return Reusable StateIO yielding `SwapchainRecreated`, `SwapchainMinimized`, stop, or error.
 */
template <state TState>
[[nodiscard]] constexpr auto create_state_io()
{
    using fnfelt::literals::operator""_ss;
    namespace state_io = fnfelt::monad::state_io;

    // StateIO extracting long-lived device and window handles from boxed resource state.
    auto context = detail::read_recreation_context::create_state_io<TState>();

    // StateIO providing validated surface, pixel and physical image-limit choices.
    auto prepared = state_io::and_then<"prepare_presentation_swapchain"_ss>(
        std::move(context),
        detail::prepare_recreation_swapchain::create_state_io_from_context<TState>);

    // StateIO retiring any live swapchain once before assembling replacement framebuffers.
    auto replaced = state_io::and_then<"replace_presentation_framebuffers"_ss>(
        std::move(prepared), detail::replace_prepared_framebuffers::create_state_io<TState>);

    // StateIO mapping zero drawable extents to SwapchainMinimized without retiring live state.
    return state_io::or_else<"handle_minimized_swapchain"_ss>(
        std::move(replaced), detail::recover_minimized_swapchain::create_state_io<TState>);
}
}  // namespace recreate_presentation_framebuffers
}  // namespace vulkandemo::vulkan
