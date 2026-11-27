// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/swapchain_recreation.hpp
 *
 * Stateful swapchain retirement, framebuffer replacement and generation validation.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/monad/reader_io.hpp>
#include <fnfelt/monad/state_io.hpp>

#include "../../sdl/managed_handles_types.hpp"
#include "../managed_handles_types.hpp"
#include "../presentation_device_types.hpp"
#include "../presentation_framebuffers_types.hpp"
#include "../presentation_swapchain.hpp"
#include "../presentation_swapchain_types.hpp"
#include "../renderer_errors.hpp"
#include "../swapchain_framebuffers.hpp"
#include "../swapchain_framebuffers_types.hpp"
#include "../swapchain_generation_types.hpp"
#include "../swapchain_recreation_types.hpp"

namespace vulkandemo::vulkan::require_live_framebuffers
{
/** Internal lookup actions for generation-checked framebuffer access. */
namespace detail
{
/**
 * Resolves live presentation framebuffers only when the active generation matches @p expected.
 *
 * @param framebuffers_state Current persistent swapchain framebuffer state.
 * @param expected Generation required by the caller.
 * @return Live framebuffers for @p expected, or `StaleSwapchainGeneration` otherwise.
 */
auto resolve_live_framebuffers(
    SwapchainFramebuffersState const & framebuffers_state, swapchain_generation expected)
    -> renderer_result<PresentationFramebuffers>;

/**
 * Wraps live-generation lookup for `reader_io::create` without exposing full state to IO.
 *
 * @tparam TState Execution state type.
 * @param expected Required framebuffer generation.
 * @param execution_state Borrowed execution state.
 * @return Deferred IO checking whether @p expected is currently live.
 */
template <class TState>
constexpr auto reader_io_action(swapchain_generation expected, TState const & execution_state)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable checking whether expected matches the unpacked generation snapshot.
    auto check_live = std::bind_front(
        resolve_live_framebuffers,
        execution_state.resources.get().swapchain_framebuffers,
        expected);

    // IO providing matching framebuffers or StaleSwapchainGeneration without retaining full state.
    return io::create<"require_live_framebuffers"_ss>(std::move(check_live));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::require_live_framebuffers

namespace vulkandemo::vulkan::recreate_presentation_framebuffers
{
/** Internal retirement, replacement and recovery steps for swapchain recreation. */
namespace detail
{
/** Long-lived presentation device and window owners extracted from persistent state. */
struct RecreationContext
{
    /** Retained device, surface and selected presentation queues. */
    PresentationDevice presentation_device;
    /** Nonempty Vulkan-capable window associated with the device's surface. */
    sdl::window_ptr window;
};

/** Swapchain predecessor, reusable render pass and monotonic counter extracted at retirement. */
struct RetiredSwapchainInputs
{
    /** Long-lived device, surface and queue owners from the persistent state box. */
    PresentationDevice presentation_device;
    /** Prior swapchain handed off to native replacement, or empty when none is live. */
    swapchain_ptr old_swapchain;
    /** Prior clear-and-present pass eligible for format-matched reuse. */
    CompatibleRenderPass existing_render_pass;
    /** Monotonic generation reserved for the upcoming creation attempt. */
    swapchain_generation next_generation;
};

/**
 * Classifies zero-extent preparation errors as ordinary minimized state while forwarding errors.
 *
 * @param error Failure reported by swapchain preparation or framebuffer replacement.
 * @return Minimized outcome for unavailable extents, otherwise the unmodified renderer error.
 */
auto classify_minimized_or_error(renderer_error error) -> swapchain_recreation_result;

/**
 * Summarizes newly stored framebuffers by their active generation.
 *
 * @param generation Active generation stored for the framebuffers.
 * @param framebuffers Stored presentation framebuffers (ignored after state publication).
 * @return Recreation outcome carrying @p generation.
 */
auto make_recreated_outcome(
    swapchain_generation generation, PresentationFramebuffers const & framebuffers)
    -> swapchain_recreation_outcome;

/**
 * Publishes newly constructed framebuffers at their reserved generation in immutable boxed
 * storage.
 *
 * @tparam TState Execution state type.
 * @param generation Monotonic generation assigned before framebuffer creation.
 * @param framebuffers Newly assembled presentation framebuffers.
 * @param execution_state Retired execution state receiving @p framebuffers.
 * @return Updated state owning the live framebuffers at @p generation.
 */
template <class TState>
constexpr auto store_live_presentation_framebuffers(
    swapchain_generation generation,
    PresentationFramebuffers const & framebuffers,
    TState execution_state) -> TState
{
    using resources_type =
        typename std::remove_cvref_t<decltype(execution_state.resources)>::value_type;
    execution_state.resources =
        std::move(execution_state.resources)
            .update(
                [generation, &framebuffers](resources_type resources)
                {
                    resources.swapchain_framebuffers.live =
                        LivePresentationFramebuffers{generation, framebuffers};
                    return resources;
                });
    return execution_state;
}

/** Extraction of long-lived presentation device and window owners from boxed state. */
namespace read_recreation_context
{
/**
 * Packages extracted device and window handles as one IO action.
 *
 * @param presentation_device Retained presentation device, surface and queues.
 * @param window Nonempty Vulkan-capable window associated with the device's surface.
 * @return Extracted device/window handles.
 */
inline auto io_action(PresentationDevice presentation_device, sdl::window_ptr window)
    -> RecreationContext pre(presentation_device.device != nullptr)
        pre(presentation_device.surface != nullptr && window != nullptr)
{
    return {std::move(presentation_device), std::move(window)};
}

/**
 * Unpacks long-lived device and window handles from borrowed execution state for
 * `reader_io::create`.
 *
 * @tparam TState Execution state type.
 * @param execution_state Borrowed execution state.
 * @return Deferred IO producing long-lived context handles.
 */
template <class TState>
constexpr auto reader_io_action(TState const & execution_state)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    auto const & resources = execution_state.resources.get();

    // Callable copying long-lived device and window handles out without retaining full state boxes.
    auto read_context = std::bind_front(io_action, resources.presentation_device, resources.window);

    // IO supplying device and window owners for swapchain preparation.
    return io::create<"read_recreation_context"_ss>(std::move(read_context));
}

/**
 * Plans extraction of long-lived device and window owners from boxed resource state.
 *
 * @tparam TState Execution state type.
 * @return StateIO providing long-lived context handles and unchanged state.
 */
template <class TState>
constexpr auto create_state_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Read-only ReaderIO unpacking device and window handles without passing state into IO actions.
    auto read_context =
        reader_io::create<"read_recreation_context"_ss, TState>(reader_io_action<TState>);
    return fnfelt::monad::state_io::lift<"read_recreation_context"_ss, TState>(
        std::move(read_context));
}
}  // namespace read_recreation_context

/** Lifted surface-support discovery and swapchain configuration preparation. */
namespace prepare_recreation_swapchain
{
/**
 * Lifts live surface and image-parameter preparation from an extracted context snapshot.
 *
 * @tparam TState Execution state type.
 * @param context Long-lived device, surface and window owners.
 * @return StateIO providing validated swapchain configuration or a renderer error.
 */
template <class TState>
constexpr auto create_state_io_from_context(RecreationContext context)
{
    using fnfelt::literals::operator""_ss;
    return fnfelt::monad::state_io::lift<"prepare_presentation_swapchain"_ss, TState>(
        prepare_presentation_swapchain::create_reader_io<TState>(
            context.presentation_device, std::move(context.window)));
}
}  // namespace prepare_recreation_swapchain

/** Monotonic generation advancement and pre-create retirement of live framebuffers. */
namespace retire_active_swapchain
{
/**
 * Advances generation and extracts predecessor inputs from borrowed state fields as one IO action.
 *
 * @param presentation_device Long-lived device, surface and queue owners.
 * @param current Current swapchain framebuffer generations and live bundle.
 * @return Extracted retirement inputs carrying the reserved next generation and prior swapchain.
 */
inline auto io_action(
    PresentationDevice presentation_device, SwapchainFramebuffersState const & current)
    -> RetiredSwapchainInputs
{
    swapchain_generation next_generation{value_of(current.latest_generation) + 1};
    RetiredSwapchainInputs inputs{std::move(presentation_device), {}, {}, next_generation};
    if (current.live)
    {
        // Extract the live predecessor and render pass before clearing state so replacement
        // creation can hand off oldSwapchain and reuse a format-matched render pass.
        PresentationFramebuffers const & framebuffers = current.live->framebuffers;
        PresentationSwapchain const & presentation_swapchain =
            framebuffers.presentation_image_views.presentation_swapchain_images
                .presentation_swapchain;
        inputs.old_swapchain = presentation_swapchain.swapchain;
        inputs.existing_render_pass = CompatibleRenderPass{
            presentation_swapchain.configuration.surface_format.format, framebuffers.render_pass};
    }
    return inputs;
}

/**
 * Wraps swapchain input extraction for `reader_io::create` without mutating state in IO.
 *
 * @tparam TState Execution state type.
 * @param execution_state Borrowed execution state.
 * @return Deferred IO producing extracted retirement inputs.
 */
template <class TState>
constexpr auto reader_io_action(TState const & execution_state)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;
    auto const & resources = execution_state.resources.get();

    // Callable extracting generation and handoff handles before StateIO clears live framebuffers.
    auto extract_inputs =
        std::bind_front(io_action, resources.presentation_device, resources.swapchain_framebuffers);

    // IO producing extracted handoff inputs without keeping a reference to the whole state box.
    return io::create<"extract_retired_swapchain_inputs"_ss>(std::move(extract_inputs));
}

/**
 * Clears live framebuffers and advances generation in immutable boxed storage prior to creation.
 *
 * @tparam TState Execution state type.
 * @param inputs Extracted handoff inputs holding the reserved generation.
 * @param execution_state Current execution state whose live framebuffers are retired.
 * @return Updated state holding the reserved generation and empty live framebuffers.
 */
template <class TState>
constexpr auto store_retired_swapchain(
    RetiredSwapchainInputs const & inputs, TState execution_state) -> TState
{
    // Replace the immutable box so sole-owner prior framebuffers and views destroy on exit
    // before vkCreateSwapchainKHR runs, while inputs.old_swapchain stays alive for handoff.
    using resources_type =
        typename std::remove_cvref_t<decltype(execution_state.resources)>::value_type;
    swapchain_generation next_generation = inputs.next_generation;
    execution_state.resources = std::move(execution_state.resources)
                                    .update(
                                        [next_generation](resources_type resources)
                                        {
                                            resources.swapchain_framebuffers.latest_generation =
                                                next_generation;
                                            resources.swapchain_framebuffers.live.reset();
                                            return resources;
                                        });
    return execution_state;
}

/**
 * Plans monotonic generation advancement and pre-create retirement of live framebuffers.
 *
 * @tparam TState Execution state type.
 * @return StateIO producing extracted handoff inputs and cleared live state.
 */
template <class TState>
constexpr auto create_state_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    namespace state_io = fnfelt::monad::state_io;

    // ReaderIO extracting prior handles and next generation without owning full state.
    auto extract_inputs =
        reader_io::create<"extract_retired_swapchain_inputs"_ss, TState>(reader_io_action<TState>);

    // StateIO clearing live framebuffers immediately after input extraction via state_io::store.
    auto lifted_inputs =
        state_io::lift<"extract_retired_swapchain_inputs"_ss, TState>(std::move(extract_inputs));
    return state_io::store<"retire_active_swapchain"_ss>(
        std::move(lifted_inputs), store_retired_swapchain<TState>);
}
}  // namespace retire_active_swapchain

/** Replacement framebuffer assembly and success-only publication into state. */
namespace build_and_store_framebuffers
{
/**
 * Builds framebuffers from retired handoff inputs and publishes them to state only on success.
 *
 * @tparam TState Execution state type.
 * @param prepared Validated swapchain configuration and surface capabilities.
 * @param inputs Retained device, predecessor swapchain, reusable pass and reserved generation.
 * @return StateIO yielding recreated generation summary or preserving retired state on failure.
 */
template <class TState>
constexpr auto create_state_io(PreparedSwapchain prepared, RetiredSwapchainInputs inputs)
{
    using fnfelt::literals::operator""_ss;
    namespace state_io = fnfelt::monad::state_io;

    // StateIO building replacement framebuffers while leaving live state cleared until success.
    auto built = state_io::lift<"build_recreated_framebuffers"_ss, TState>(
        build_prepared_swapchain_framebuffers::create_reader_io<TState>(
            std::move(inputs.presentation_device),
            std::move(inputs.old_swapchain),
            std::move(inputs.existing_render_pass),
            prepared));

    // Publication mutator storing recreated framebuffers only on successful completion.
    auto store_framebuffers =
        std::bind_front(store_live_presentation_framebuffers<TState>, inputs.next_generation);

    // Publication runs only for successful framebuffers; errors and stops retain cleared live
    // state.
    auto stored = state_io::store<"store_recreated_framebuffers"_ss>(
        std::move(built), std::move(store_framebuffers));

    // Mapper summarizing newly stored framebuffers by their assigned generation.
    auto summarize_outcome = std::bind_front(make_recreated_outcome, inputs.next_generation);

    // StateIO replacing the large framebuffers payload with its lightweight generation summary.
    return state_io::transform<"summarize_recreated_framebuffers"_ss>(
        std::move(stored), std::move(summarize_outcome));
}
}  // namespace build_and_store_framebuffers

/** Atomic retirement and framebuffer replacement for a validated swapchain preparation. */
namespace replace_prepared_framebuffers
{
/**
 * Atomically retires any live swapchain and replaces framebuffers for a validated preparation.
 *
 * @tparam TState Execution state type.
 * @param prepared Validated swapchain configuration and surface capabilities.
 * @return StateIO producing recreated summary or renderer error with retired state preserved.
 */
template <class TState>
constexpr auto create_state_io(PreparedSwapchain prepared)
{
    using fnfelt::literals::operator""_ss;
    namespace state_io = fnfelt::monad::state_io;

    // StateIO advancing latest_generation, extracting handoff inputs and clearing live state.
    auto retired = retire_active_swapchain::create_state_io<TState>();

    // Continuation building replacement framebuffers from the retired predecessor inputs.
    auto build_and_store =
        std::bind_front(build_and_store_framebuffers::create_state_io<TState>, prepared);

    // StateIO assembling replacement framebuffers and publishing them on success.
    return state_io::and_then<"build_and_store_framebuffers"_ss>(
        std::move(retired), std::move(build_and_store));
}
}  // namespace replace_prepared_framebuffers

/** Translation of zero-extent preparation errors into ordinary minimized outcomes. */
namespace recover_minimized_swapchain
{
/**
 * Recovers unavailable-extent preparation failures into minimized success while keeping other
 * errors intact.
 *
 * @tparam TState Execution state type.
 * @param error Original preparation or replacement error.
 * @return StateIO holding minimized success or the preserved error with unchanged state.
 */
template <class TState>
constexpr auto create_state_io(renderer_error error)
{
    using fnfelt::literals::operator""_ss;
    return fnfelt::monad::state_io::just<"handle_minimized_swapchain"_ss, TState>(
        classify_minimized_or_error(std::move(error)));
}
}  // namespace recover_minimized_swapchain
}  // namespace detail
}  // namespace vulkandemo::vulkan::recreate_presentation_framebuffers
