// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/presentation_swapchain.hpp
 *
 * Live swapchain setup and replacement for a presentation device.
 */
#pragma once

#include <functional>
#include <utility>

#include <fnfelt/monad/reader_io.hpp>

#include "../sdl/drawable_size.hpp"
#include "../sdl/managed_handles_types.hpp"
#include "./image_format_properties.hpp"
#include "./managed_handles_types.hpp"
#include "./presentation_device_types.hpp"
#include "./presentation_swapchain_types.hpp"
#include "./renderer_errors.hpp"
#include "./swapchain.hpp"
#include "./swapchain_support.hpp"
#include "detail/presentation_swapchain.hpp"

namespace vulkandemo::vulkan
{
/** Surface-support discovery, configuration selection and physical image-limit validation. */
namespace prepare_presentation_swapchain
{
/** Capabilities needed to discover swapchain support and validate physical image limits. */
template <class TEnvironment>
concept environment = query_swapchain_support::environment<TEnvironment> &&
    sdl::sdl_vulkan_get_drawable_size::environment<TEnvironment> &&
    vk_get_physical_device_image_format_properties::environment<TEnvironment>;

/**
 * Plans support discovery, configuration selection and physical image-limit validation.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param presentation_device Retained device, surface and physical device handles.
 * @param window Nonempty window owner associated with that surface.
 * @return Reusable ReaderIO providing validated swapchain preparation or a renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice const & presentation_device, sdl::window_ptr window)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIOs providing surface support and live pixels while retaining their respective owners.
    auto support = query_swapchain_support::create_reader_io<TEnvironment>(
        presentation_device.physical_device, presentation_device.surface);
    auto drawable =
        sdl::sdl_vulkan_get_drawable_size::create_reader_io<TEnvironment>(std::move(window));
    auto snapshots = reader_io::sequence<"query_swapchain_inputs"_ss, TEnvironment>(
        std::move(support), std::move(drawable));

    // ReaderIO providing successful snapshots or the original support-query failure.
    auto inputs = reader_io::transform<"sequence_swapchain_input_results"_ss>(
        std::move(snapshots), detail::sequence_swapchain_input_results);

    // ReaderIO providing selected choices or the preparation's configuration failure.
    auto preparation =
        reader_io::transform<"prepare_swapchain"_ss>(std::move(inputs), detail::prepare_swapchain);

    // Continuation querying and checking physical image limits on the device's physical GPU.
    auto validate_limits = std::bind_front(
        detail::query_and_validate_swapchain_image_parameters::create_reader_io<TEnvironment>,
        presentation_device.physical_device);

    // ReaderIO providing a configuration whose image parameters satisfy physical limits.
    return reader_io::and_then<"query_swapchain_image_limits"_ss>(
        std::move(preparation), std::move(validate_limits));
}
}  // namespace prepare_presentation_swapchain

/** Swapchain ownership creation from validated swapchain choices. */
namespace create_prepared_swapchain
{
/** Capabilities needed to acquire a presentation swapchain from validated choices. */
template <class TEnvironment>
concept environment = vk_create_swapchain_khr::environment<TEnvironment>;

/**
 * Plans swapchain ownership acquisition from a validated preparation, optionally retiring a
 * predecessor.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param presentation_device Retained device, surface and queues.
 * @param old_swapchain Optional non-retired predecessor retained only through creation.
 * @param prepared Validated image choices and surface facts.
 * @return Reusable ReaderIO providing owned presentation resources or the original creation
 * failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device, swapchain_ptr old_swapchain, PreparedSwapchain prepared)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the native swapchain owner with parents and optional predecessor handoff.
    auto create = vk_create_swapchain_khr::create_reader_io<TEnvironment>(
        presentation_device,
        prepared.configuration,
        prepared.capabilities,
        std::move(old_swapchain));

    // ReaderIO providing creation failures in the shared renderer error domain.
    auto create_with_renderer_errors = reader_io::transform_error<"swapchain_creation_error"_ss>(
        std::move(create), renderer_error_from_vulkan_failure);

    // ReaderIO providing the selected configuration and queue context with successful ownership.
    return reader_io::transform<"make_presentation_swapchain"_ss>(
        std::move(create_with_renderer_errors),
        std::bind_front(
            detail::make_presentation_swapchain,
            std::move(presentation_device),
            prepared.configuration));
}
}  // namespace create_prepared_swapchain

/** Live swapchain setup and replacement for a presentation device. */
namespace create_presentation_swapchain
{
/** Capabilities needed to query and acquire a presentation swapchain. */
template <class TEnvironment>
concept environment = prepare_presentation_swapchain::environment<TEnvironment> &&
    create_prepared_swapchain::environment<TEnvironment>;

/**
 * Plans a presentation swapchain using live drawable pixels, optionally retiring a predecessor.
 *
 * The window must be the Vulkan-capable window associated with the device's surface. A nonempty
 * @p old_swapchain must be non-retired for that device and surface; otherwise the window must have
 * no existing swapchain. Pre-creation failures such as zero drawable extents (`unavailable_extent`)
 * do not invoke `vkCreateSwapchainKHR` and do not retire @p old_swapchain. Once native creation
 * runs, @p old_swapchain is retired unconditionally even if creation fails; never replay a
 * replacement plan with that retired handle. Default format, presentation and image-count policies
 * select ordinary per-image presentation. Unavailable extents, unsupported policy and image limits
 * report a renderer error; cancellation remains distinct. Synchronize host access to the surface
 * throughout execution. The borrowed API and serviced main context must outlive plans and owners;
 * complete GPU work and child cleanup before final release.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param presentation_device Retained device, surface and selected presentation queues.
 * @param window Nonempty window owner associated with that surface.
 * @param old_swapchain Optional non-retired predecessor retained only through creation.
 * @return Reusable ReaderIO providing an owning presentation swapchain, stop, or renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device,
    sdl::window_ptr window,
    swapchain_ptr old_swapchain = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing validated surface, pixel and physical image-limit choices.
    auto prepared = prepare_presentation_swapchain::create_reader_io<TEnvironment>(
        presentation_device, std::move(window));

    // Continuation providing owned swapchain resources with optional predecessor handoff.
    auto create_swapchain = std::bind_front(
        create_prepared_swapchain::create_reader_io<TEnvironment>,
        std::move(presentation_device),
        std::move(old_swapchain));

    // ReaderIO providing owned presentation resources with optional predecessor handoff.
    return reader_io::and_then<"create_presentation_swapchain"_ss>(
        std::move(prepared), std::move(create_swapchain));
}
}  // namespace create_presentation_swapchain
}  // namespace vulkandemo::vulkan
