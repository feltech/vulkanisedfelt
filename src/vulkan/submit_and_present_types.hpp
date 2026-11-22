// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/submit_and_present_types.hpp
 *
 * Queues and outcomes for bounded submission and presentation.
 */
#pragma once

#include <vulkan/vulkan_core.h>

#include "./errors.hpp"
#include "./image_acquisition_types.hpp"
#include "./managed_handles_types.hpp"

namespace vulkandemo::vulkan
{
/** Logical device and queue handles used for bounded submission and presentation. */
struct PresentationQueues
{
    /** Retained logical device owning both queues. */
    device_ptr device;
    /** Graphics queue compatible with the submitted command recording. */
    VkQueue graphics_queue;
    /** Presentation-capable queue for the target swapchain's surface. */
    VkQueue present_queue;
};

/** A presented image whose acquisition, rendering and presentation uses permit release. */
struct CompletedPresentation
{
    /** Index of the presented swapchain image. */
    swapchain_image_index image_index;
    /** Whether acquisition or presentation reported a suboptimal swapchain. */
    bool is_suboptimal;
};

/** Outcome returned after all potentially queued uses permit resource release. */
using completed_presentation_result = vulkan_result<CompletedPresentation>;
}  // namespace vulkandemo::vulkan
