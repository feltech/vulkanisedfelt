// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/fence.hpp
 *
 * Deferred creation of owned unsignaled fences.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "./managed_handles_types.hpp"
#include "detail/fence.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of owned unsignaled fences. */
namespace vk_create_fence
{
/** Commands needed to create and release a fence. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkFenceCreateInfo const * info,
             VkFence * fence,
             VkFence handle)
{
    {execution_environment.api.get().vk_create_fence(device, info, nullptr, fence)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_fence(device, handle, nullptr)}->std::same_as<void>;
};

/**
 * Provides fence creation from a borrowed command implementation.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @return Deferred fence creation.
 */
template <class TApi>
[[nodiscard]] constexpr auto create_io(std::reference_wrapper<TApi> api, device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing an owned unsignaled fence with its device retained.
    auto create_fence_with_device =
        std::bind_front(detail::io_action<TApi>, api, std::move(device));

    // IO providing fence ownership or the original Vulkan failure.
    return io::create<"vk_create_fence"_ss>(std::move(create_fence_with_device));
}

/**
 * Plans creation of an owned unsignaled fence.
 *
 * The fence begins unsignaled, ready for its first queue submission. Keep the borrowed API alive
 * through cleanup, complete queue submissions using the fence, and externally synchronize host
 * access before final release.
 *
 * @tparam TEnvironment Execution capabilities needed to create and release a fence.
 * @param device Retained logical device.
 * @return Reusable ReaderIO providing ownership or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing fence creation with the logical device retained.
    auto create_fence = std::bind_front(detail::reader_io_action<TEnvironment>, std::move(device));

    // ReaderIO providing an owned unsignaled fence.
    return reader_io::create<"vk_create_fence"_ss, TEnvironment>(std::move(create_fence));
}
}  // namespace vk_create_fence
}  // namespace vulkandemo::vulkan
