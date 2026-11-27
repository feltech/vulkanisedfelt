// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/presentation_swapchain.hpp
 *
 * Preparation and acquisition of presentation swapchains.
 */
#pragma once

#include <functional>
#include <tuple>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../../sdl/drawable_size_types.hpp"
#include "../errors.hpp"
#include "../image_format_properties.hpp"
#include "../managed_handles_types.hpp"
#include "../presentation_device_types.hpp"
#include "../presentation_swapchain_types.hpp"
#include "../renderer_errors.hpp"
#include "../swapchain_configuration_types.hpp"
#include "../swapchain_support_types.hpp"

namespace vulkandemo::vulkan::prepare_presentation_swapchain
{
/** Internal swapchain preparation and image-limit validation steps. */
namespace detail
{
/** Successful surface support and live drawable snapshots. */
using swapchain_input_values = std::tuple<SwapchainSupport, sdl::DrawableSize>;

/**
 * Sequences swapchain inputs while preserving unsuccessful support-query outcomes.
 *
 * @param support Support-query outcome.
 * @param drawable Live drawable dimensions.
 * @return Successful snapshots or the unsuccessful support-query outcome.
 */
auto sequence_swapchain_input_results(
    vulkan_result<SwapchainSupport> support, sdl::DrawableSize drawable)
    -> renderer_result<swapchain_input_values>;

/**
 * Selects renderer choices or reports the first unavailable requirement.
 *
 * @param support Successful surface facts.
 * @param drawable Live drawable dimensions.
 * @return Prepared choices or a configuration failure.
 */
auto prepare_swapchain(SwapchainSupport support, sdl::DrawableSize drawable)
    -> renderer_result<PreparedSwapchain>;

/**
 * Translates image-format rejection into a renderer configuration failure.
 *
 * @param failure Original image query failure.
 * @return Configuration failure or the original operational failure.
 */
auto swapchain_image_query_error(VulkanFailure failure) -> renderer_error;

/**
 * Checks that the selected one-layer, one-mip, one-sample image fits the physical limits.
 *
 * @param prepared Selected configuration and surface facts.
 * @param properties Successful 2D optimal color-attachment limits for the selected UNORM format.
 * @return Validated preparation or an unsupported-image failure.
 */
auto validate_swapchain_image_parameters(
    PreparedSwapchain prepared, VkImageFormatProperties properties)
    -> renderer_result<PreparedSwapchain> pre(properties.maxExtent.depth >= 1)
        pre(properties.maxMipLevels >= 1) pre(properties.maxArrayLayers >= 1)
            pre((properties.sampleCounts & VK_SAMPLE_COUNT_1_BIT) != 0);

/** Image-format limit queries and parameter validation for a prepared swapchain. */
namespace query_and_validate_swapchain_image_parameters
{
/**
 * Provides validated image parameters for a prepared swapchain.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param physical_device Borrowed physical device.
 * @param prepared Selected configuration and surface facts.
 * @return ReaderIO providing validated image choices or an unsuccessful query/validation outcome.
 */
template <class TEnvironment>
constexpr auto create_reader_io(VkPhysicalDevice physical_device, PreparedSwapchain prepared)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Surface capabilities bound the drawable area; VUID-VkSwapchainCreateInfoKHR-imageFormat-01778
    // additionally requires the chosen image description to fit physical image-format limits.
    auto query = vk_get_physical_device_image_format_properties::create_reader_io<TEnvironment>(
        physical_device,
        prepared.configuration.surface_format.format,
        VK_IMAGE_TYPE_2D,
        VK_IMAGE_TILING_OPTIMAL,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        0);

    // ReaderIO distinguishing unsupported images from operational query failures.
    auto query_with_renderer_errors = reader_io::transform_error<"swapchain_image_query_error"_ss>(
        std::move(query), swapchain_image_query_error);

    // Validator checking whether the selected extent fits this format's queried limits.
    auto validate_image = std::bind_front(validate_swapchain_image_parameters, prepared);

    // ReaderIO providing validated choices or the validation's configuration failure.
    return reader_io::transform<"validate_swapchain_image_parameters"_ss>(
        std::move(query_with_renderer_errors), std::move(validate_image));
}
}  // namespace query_and_validate_swapchain_image_parameters
}  // namespace detail
}  // namespace vulkandemo::vulkan::prepare_presentation_swapchain

namespace vulkandemo::vulkan::create_prepared_swapchain
{
/** Internal presentation swapchain assembly helpers. */
namespace detail
{
/**
 * Joins acquired ownership with the selected context.
 *
 * @param presentation_device Retained device, surface and queues.
 * @param configuration Acquired swapchain configuration.
 * @param swapchain Acquired swapchain ownership.
 * @return Owning presentation context.
 */
auto make_presentation_swapchain(
    PresentationDevice presentation_device,
    SwapchainConfiguration configuration,
    swapchain_ptr swapchain) -> PresentationSwapchain;
}  // namespace detail
}  // namespace vulkandemo::vulkan::create_prepared_swapchain
