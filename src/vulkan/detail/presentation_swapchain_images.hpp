// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/presentation_swapchain_images.hpp
 *
 * Image retrieval for an acquired presentation swapchain.
 */
#pragma once

#include "../presentation_swapchain_images_types.hpp"
#include "../presentation_swapchain_types.hpp"
#include "../swapchain_images_types.hpp"

namespace vulkandemo::vulkan::get_presentation_swapchain_images
{
/** Internal presentation-swapchain image retention helpers. */
namespace detail
{
/**
 * Joins presentation configuration with retrieved images and their retained owner.
 *
 * @param presentation_swapchain Acquired presentation context.
 * @param snapshot Retrieved image handles with matching swapchain ownership.
 * @return Complete presentation image context.
 */
auto make_presentation_swapchain_images(
    PresentationSwapchain presentation_swapchain, SwapchainImages snapshot)
    -> PresentationSwapchainImages;
}  // namespace detail
}  // namespace vulkandemo::vulkan::get_presentation_swapchain_images
