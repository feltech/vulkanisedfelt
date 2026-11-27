// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/presentation_swapchain_images.hpp
 *
 * Presentation swapchain setup with retained swapchain images.
 */
#pragma once

#include <functional>
#include <utility>

#include <fnfelt/monad/reader_io.hpp>

#include "../sdl/managed_handles_types.hpp"
#include "./managed_handles_types.hpp"
#include "./presentation_device_types.hpp"
#include "./presentation_swapchain.hpp"
#include "./presentation_swapchain_types.hpp"
#include "./renderer_errors.hpp"
#include "./swapchain_images.hpp"
#include "detail/presentation_swapchain_images.hpp"

namespace vulkandemo::vulkan
{
/** Image retrieval for an already acquired presentation swapchain. */
namespace get_presentation_swapchain_images
{
/** Capabilities needed to retrieve images for an acquired presentation swapchain. */
template <class TEnvironment>
concept environment = vk_get_swapchain_images_khr::environment<TEnvironment>;

/**
 * Plans image retrieval for an already acquired presentation swapchain context.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param presentation_swapchain Acquired presentation swapchain retained throughout image use.
 * @return Reusable ReaderIO providing the complete image context or a renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(PresentationSwapchain presentation_swapchain)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing image handles with their retained native owner.
    auto query = vk_get_swapchain_images_khr::create_reader_io<TEnvironment>(
        presentation_swapchain.presentation_device.device, presentation_swapchain.swapchain);

    // ReaderIO preserving the original Vulkan query failure in the renderer error domain.
    auto query_with_renderer_errors = reader_io::transform_error<"swapchain_image_query_error"_ss>(
        std::move(query), renderer_error_from_vulkan_failure);

    // ReaderIO providing image handles together with configuration, queues and all parents.
    return reader_io::transform<"make_presentation_swapchain_images"_ss>(
        std::move(query_with_renderer_errors),
        std::bind_front(
            detail::make_presentation_swapchain_images, std::move(presentation_swapchain)));
}
}  // namespace get_presentation_swapchain_images

/** Presentation swapchain setup with retained swapchain images. */
namespace create_presentation_swapchain_images
{
/** Capabilities needed to create a presentation swapchain and retrieve its images. */
template <class TEnvironment>
concept environment = create_presentation_swapchain::environment<TEnvironment> &&
    get_presentation_swapchain_images::environment<TEnvironment>;

/**
 * Plans swapchain creation and retrieval of its presentable images, optionally replacing a prior
 * swapchain.
 *
 * The window must match the device's surface. Creation follows the same requirements as
 * create_presentation_swapchain::create_reader_io, including optional @p old_swapchain retirement.
 * Returned image handles borrow their lifetime from the returned presentation context; keep that
 * owner alive during image use. Retrieval does not acquire an image for rendering or submit GPU
 * work. The borrowed API and serviced main context must outlive all plans and owners.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param presentation_device Retained presentation device, surface and queues.
 * @param window Nonempty Vulkan-capable window associated with that surface.
 * @param old_swapchain Optional non-retired predecessor retained only through creation.
 * @return Reusable ReaderIO providing images and ownership, stop, or renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device,
    sdl::window_ptr window,
    swapchain_ptr old_swapchain = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the acquired swapchain and its selected presentation configuration.
    auto create_swapchain = create_presentation_swapchain::create_reader_io<TEnvironment>(
        std::move(presentation_device), std::move(window), std::move(old_swapchain));

    // ReaderIO providing borrowed images with all ownership required throughout their use.
    return reader_io::and_then<"get_presentation_swapchain_images"_ss>(
        std::move(create_swapchain),
        get_presentation_swapchain_images::create_reader_io<TEnvironment>);
}
}  // namespace create_presentation_swapchain_images
}  // namespace vulkandemo::vulkan
