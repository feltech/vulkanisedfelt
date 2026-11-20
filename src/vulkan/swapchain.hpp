// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain.hpp
 *
 * Deferred initial swapchain creation.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./presentation_device_types.hpp"
#include "./swapchain_configuration_types.hpp"
#include "detail/swapchain.hpp"

namespace vulkandemo::vulkan
{
/** Deferred initial swapchain creation. */
namespace vk_create_swapchain_khr
{
/** Commands needed to create and destroy a swapchain. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkSwapchainCreateInfoKHR const * info,
             VkAllocationCallbacks const * allocator,
             VkSwapchainKHR * swapchain)
{
    {execution_environment.api.get().vk_create_swapchain_khr(device, info, allocator, swapchain)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_swapchain_khr(device, *swapchain, allocator)}
        ->std::same_as<void>;
};

/**
 * Plans an initial ordinary per-image swapchain with default allocation.
 *
 * The device must enable VK_KHR_swapchain. Configuration must be validated against current
 * surface and image-format limits for 2D optimal color-attachment images, one mip, layer and
 * sample. The native window must have no existing swapchain. This operation uses the surface's
 * current transform, supported alpha, and concurrent sharing only for separate queue families.
 * Synchronize host access to the surface during creation. Release prior successful owners
 * before replaying this initial-creation plan. The borrowed API must outlive all owners;
 * finish GPU work and child cleanup before final release.
 *
 * @param presentation_device Retained logical device, surface and selected queue families.
 * @param configuration Validated ordinary swapchain choices.
 * @param capabilities Current surface capability snapshot.
 * @return Reusable ReaderIO providing ownership or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationDevice presentation_device,
    SwapchainConfiguration configuration,
    VkSurfaceCapabilitiesKHR capabilities)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing acquisition with retained parents and stable configuration values.
    auto create_swapchain = std::bind_front(
        detail::reader_io_action<TEnvironment>,
        std::move(presentation_device),
        configuration,
        capabilities);

    // ReaderIO providing a newly owned swapchain or the unmodified Vulkan failure.
    return reader_io::create<"vk_create_swapchain_khr"_ss, TEnvironment>(
        std::move(create_swapchain));
}
}  // namespace vk_create_swapchain_khr
}  // namespace vulkandemo::vulkan
