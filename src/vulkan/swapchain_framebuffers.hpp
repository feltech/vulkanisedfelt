// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain_framebuffers.hpp
 *
 * Deferred assembly of swapchain framebuffers with compatible render-pass reuse.
 */
#pragma once

#include <functional>
#include <utility>

#include <fnfelt/monad/reader_io.hpp>

#include "../sdl/managed_handles_types.hpp"
#include "./managed_handles_types.hpp"
#include "./presentation_device_types.hpp"
#include "./presentation_framebuffers.hpp"
#include "./presentation_image_views.hpp"
#include "./presentation_swapchain.hpp"
#include "./presentation_swapchain_images.hpp"
#include "./presentation_swapchain_types.hpp"
#include "./render_pass.hpp"
#include "./swapchain_framebuffers_types.hpp"
#include "detail/swapchain_framebuffers.hpp"

namespace vulkandemo::vulkan
{
/** Swapchain, image, view, compatible render-pass and framebuffer assembly from prepared choices.
 */
namespace build_prepared_swapchain_framebuffers
{
/** Capabilities needed to acquire a swapchain, views, compatible render pass and framebuffers. */
template <class TEnvironment>
concept environment = create_prepared_swapchain::environment<TEnvironment> &&
    get_presentation_swapchain_images::environment<TEnvironment> &&
    create_presentation_image_views::environment<TEnvironment> &&
    vk_create_render_pass::environment<TEnvironment> &&
    create_presentation_framebuffers::environment<TEnvironment>;

/**
 * Plans swapchain creation, image retrieval, views, compatible pass and framebuffers from prepared
 * surface choices.
 *
 * @tparam TEnvironment Execution capabilities supplying command implementations.
 * @param presentation_device Retained device, surface and presentation queues.
 * @param old_swapchain Optional non-retired predecessor retained only through creation.
 * @param existing_render_pass Optional prior render pass reused when the selected format matches.
 * @param prepared Validated surface, extent and image-format configuration.
 * @return Reusable ReaderIO providing complete presentation framebuffers or a renderer failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device,
    swapchain_ptr old_swapchain,
    CompatibleRenderPass existing_render_pass,
    PreparedSwapchain prepared)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the acquired swapchain, optionally handing off a prior handle.
    auto swapchain = create_prepared_swapchain::create_reader_io<TEnvironment>(
        std::move(presentation_device), std::move(old_swapchain), prepared);

    // ReaderIO providing presentable images owned through the acquired swapchain.
    auto images = reader_io::and_then<"get_swapchain_framebuffers_images"_ss>(
        std::move(swapchain), get_presentation_swapchain_images::create_reader_io<TEnvironment>);

    // ReaderIO providing color views for each retrieved swapchain image.
    auto views = reader_io::and_then<"create_swapchain_framebuffers_views"_ss>(
        std::move(images), create_presentation_image_views::create_reader_io<TEnvironment>);

    // Continuation selecting or creating a compatible pass and building presentation framebuffers.
    auto build_framebuffers = std::bind_front(
        detail::build_swapchain_framebuffers::create_reader_io<TEnvironment>,
        std::move(existing_render_pass));

    // ReaderIO providing the compatible render pass and complete presentation framebuffers.
    return reader_io::and_then<"build_swapchain_framebuffers"_ss>(
        std::move(views), std::move(build_framebuffers));
}
}  // namespace build_prepared_swapchain_framebuffers

/** Deferred swapchain, image-view, compatible render-pass and framebuffer assembly. */
namespace create_swapchain_framebuffers
{
/** Capabilities needed to assemble complete presentation framebuffers from live surface facts. */
template <class TEnvironment>
concept environment = prepare_presentation_swapchain::environment<TEnvironment> &&
    build_prepared_swapchain_framebuffers::environment<TEnvironment>;

/**
 * Plans swapchain, image views, compatible render pass and framebuffers from live surface facts.
 *
 * When a nonempty @p existing_render_pass matches the newly selected swapchain format, it is
 * reused directly without creating a new render pass; otherwise a new clear-and-present pass is
 * created for the selected format. Predecessor swapchain handoff follows
 * `create_presentation_swapchain::create_reader_io`: pre-creation failures do not invoke
 * `vkCreateSwapchainKHR` or retire @p old_swapchain, while later failures abandon only newly
 * acquired child owners after creation has already retired @p old_swapchain. Keep the borrowed
 * API and serviced main context alive through cleanup, complete GPU work and release prior
 * framebuffers and views before retiring a swapchain, and avoid replaying a plan that holds a
 * retired @p old_swapchain handle.
 *
 * @tparam TEnvironment Execution capabilities needed to query and build swapchain framebuffers.
 * @param presentation_device Retained device, surface and selected presentation queues.
 * @param window Nonempty window owner associated with that surface.
 * @param old_swapchain Optional non-retired predecessor retained only through creation.
 * @param existing_render_pass Optional prior clear-and-present pass on @p presentation_device
 * eligible for format reuse.
 * @return Reusable ReaderIO providing complete presentation framebuffers, stop, or renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device,
    sdl::window_ptr window,
    swapchain_ptr old_swapchain = {},
    CompatibleRenderPass existing_render_pass = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing validated surface, pixel and physical image-limit choices.
    auto prepared = prepare_presentation_swapchain::create_reader_io<TEnvironment>(
        presentation_device, std::move(window));

    // Continuation assembling swapchain, images, views, compatible pass and framebuffers.
    auto build_framebuffers = std::bind_front(
        build_prepared_swapchain_framebuffers::create_reader_io<TEnvironment>,
        std::move(presentation_device),
        std::move(old_swapchain),
        std::move(existing_render_pass));

    // ReaderIO assembling complete presentation framebuffers or returning a renderer failure.
    return reader_io::and_then<"build_swapchain_framebuffers"_ss>(
        std::move(prepared), std::move(build_framebuffers));
}
}  // namespace create_swapchain_framebuffers
}  // namespace vulkandemo::vulkan
