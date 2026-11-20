// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain_images.hpp
 *
 * Deferred retrieval of swapchain-owned images.
 */
#pragma once

#include <concepts>
#include <cstdint>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/swapchain_images.hpp"

namespace vulkandemo::vulkan
{
/** Deferred retrieval of swapchain-owned images. */
namespace vk_get_swapchain_images_khr
{
/** Commands needed to retrieve swapchain images. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkSwapchainKHR swapchain,
             std::uint32_t * count,
             VkImage * images)
{
    {execution_environment.api.get().vk_get_swapchain_images_khr(device, swapchain, count, images)}
        ->std::same_as<VkResult>;
};

/**
 * Plans image retrieval with at most three count/fill attempts.
 *
 * The device must own the nonempty swapchain. Its owner must retain the device and surface.
 * The borrowed API must outlive execution and all owners. Keep the returned ownership alive
 * throughout image use, and finish GPU work before its final release. Images are borrowed
 * from Vulkan and must not be destroyed individually. Exhausted retries return VK_INCOMPLETE.
 *
 * @param device Retained logical device owning the swapchain.
 * @param swapchain Retained swapchain to query.
 * @return Reusable ReaderIO providing images and ownership or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device, swapchain_ptr swapchain)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing image retrieval with retained native parents.
    auto get_swapchain_images = std::bind_front(
        detail::reader_io_action<TEnvironment>, std::move(device), std::move(swapchain));

    // ReaderIO providing a complete image snapshot and the owner anchoring its lifetime.
    return reader_io::create<"vk_get_swapchain_images_khr"_ss, TEnvironment>(
        std::move(get_swapchain_images));
}
}  // namespace vk_get_swapchain_images_khr
}  // namespace vulkandemo::vulkan
