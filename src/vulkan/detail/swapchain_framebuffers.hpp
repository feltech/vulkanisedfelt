// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/swapchain_framebuffers.hpp
 *
 * Composition of swapchains, image views, compatible render passes and framebuffers.
 */
#pragma once

#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/monad/reader_io.hpp>
#include <fnfelt/result.hpp>

#include "../errors.hpp"
#include "../managed_handles.hpp"
#include "../managed_handles_types.hpp"
#include "../presentation_device_types.hpp"
#include "../presentation_framebuffers.hpp"
#include "../presentation_image_views_types.hpp"
#include "../presentation_swapchain_types.hpp"
#include "../renderer_errors.hpp"
#include "../swapchain_framebuffers_types.hpp"
#include "./render_pass.hpp"

namespace vulkandemo::vulkan::build_prepared_swapchain_framebuffers
{
/** Internal compatible render-pass and framebuffer-assembly steps from prepared choices. */
namespace detail
{
/** Format-matched reuse or creation of a clear-and-present render pass. */
namespace acquire_compatible_render_pass
{
/**
 * Reuses a compatible clear-and-present render pass or creates one for a changed format.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param format Selected swapchain image format.
 * @param existing Optional prior render pass and its format.
 * @return Compatible render pass or the original creation failure.
 */
template <class TApi>
auto io_action(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    VkFormat format,
    CompatibleRenderPass existing) -> vulkan_result<render_pass_ptr> pre(device != nullptr)
    pre(format != VK_FORMAT_UNDEFINED)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<render_pass_ptr>;
    // TODO(DF): Replace this imperative branch with fnfelt::select once upstream fnfelt supports
    // Result-aware conditional effects and value-producing fallbacks.
    if (existing.render_pass != nullptr && existing.format == format)
    {
        // Format matches the existing compatible pass, so reuse it without a driver call.
        return result::success<result_type>(std::move(existing.render_pass));
    }
    // Either no pass existed yet or the swapchain format changed; create a matching pass.
    VkRenderPass handle = VK_NULL_HANDLE;
    VkResult status =
        vulkan::detail::create_clear_and_present_render_pass(api, device.get(), format, &handle);
    if (status != VK_SUCCESS)
    {
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::create_render_pass, status});
    }
    return result::success<result_type>(make_render_pass_ptr(handle, std::move(device), api.get()));
}

/**
 * Creates an IO reusing a compatible render pass or creating one for a changed format.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param format Selected swapchain image format.
 * @param existing Optional prior render pass and its format.
 * @return Deferred compatible render-pass acquisition.
 */
template <class TApi>
constexpr auto create_io(
    std::reference_wrapper<TApi> api,
    device_ptr device,
    VkFormat format,
    CompatibleRenderPass existing)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable reusing a matching pass without driver calls or creating one for a new format.
    auto acquire_pass =
        std::bind_front(io_action<TApi>, api, std::move(device), format, std::move(existing));

    // IO providing a compatible render pass or the original Vulkan creation failure.
    return io::create<"acquire_compatible_render_pass"_ss>(std::move(acquire_pass));
}

/**
 * Provides a compatible render pass from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution environment supplying command implementations.
 * @param device Retained logical device.
 * @param format Selected swapchain image format.
 * @param existing Optional prior render pass and its format.
 * @param environment Borrowed command capabilities.
 * @return Deferred compatible render-pass acquisition.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    device_ptr device,
    VkFormat format,
    CompatibleRenderPass existing,
    TEnvironment const & environment)
{
    return create_io(environment.api, std::move(device), format, std::move(existing));
}

/**
 * Plans compatible render-pass acquisition from a ReaderIO environment.
 *
 * @tparam TEnvironment Execution environment supplying command implementations.
 * @param device Retained logical device.
 * @param format Selected swapchain image format.
 * @param existing Optional prior render pass and its format.
 * @return ReaderIO providing a compatible render pass or the original Vulkan failure.
 */
template <class TEnvironment>
constexpr auto create_reader_io(device_ptr device, VkFormat format, CompatibleRenderPass existing)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing a clear-and-present render pass compatible with the selected format.
    auto acquire_pass = std::bind_front(
        reader_io_action<TEnvironment>, std::move(device), format, std::move(existing));

    // ReaderIO providing a compatible render pass or the original Vulkan creation failure.
    return reader_io::create<"acquire_compatible_render_pass"_ss, TEnvironment>(
        std::move(acquire_pass));
}
}  // namespace acquire_compatible_render_pass

/** Compatible render-pass acquisition and framebuffer creation from swapchain views. */
namespace build_swapchain_framebuffers
{
/**
 * Plans compatible render-pass acquisition and framebuffer creation for presentation views.
 *
 * @tparam TEnvironment Execution environment supplying command implementations.
 * @param existing_render_pass Optional prior render pass eligible for format-matched reuse.
 * @param views Acquired swapchain, borrowed images and owned color views.
 * @return ReaderIO providing complete presentation framebuffers or a renderer failure.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    CompatibleRenderPass existing_render_pass, PresentationImageViews views)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    PresentationSwapchain const & presentation_swapchain =
        views.presentation_swapchain_images.presentation_swapchain;

    // ReaderIO providing a clear-and-present render pass compatible with the selected format.
    auto render_pass = acquire_compatible_render_pass::create_reader_io<TEnvironment>(
        presentation_swapchain.presentation_device.device,
        presentation_swapchain.configuration.surface_format.format,
        std::move(existing_render_pass));

    // ReaderIO preserving native render-pass creation failures in the renderer error domain.
    auto pass_with_renderer_errors = reader_io::transform_error<"render_pass_creation_error"_ss>(
        std::move(render_pass), renderer_error_from_vulkan_failure);

    // Continuation building framebuffers matching each view and the compatible render pass.
    auto create_framebuffers = std::bind_front(
        create_presentation_framebuffers::create_reader_io<TEnvironment>, std::move(views));

    // ReaderIO providing framebuffers matching each view and the compatible render pass.
    return reader_io::and_then<"create_swapchain_framebuffers"_ss>(
        std::move(pass_with_renderer_errors), std::move(create_framebuffers));
}
}  // namespace build_swapchain_framebuffers
}  // namespace detail
}  // namespace vulkandemo::vulkan::build_prepared_swapchain_framebuffers
