// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/semaphore.hpp
 *
 * Deferred creation of owned binary semaphores.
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
#include "detail/semaphore.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of owned binary semaphores. */
namespace vk_create_semaphore
{
/** Commands needed to create and release a semaphore. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkDevice device,
             VkSemaphoreCreateInfo const * info,
             VkSemaphore * semaphore,
             VkSemaphore handle)
{
    {execution_environment.api.get().vk_create_semaphore(device, info, nullptr, semaphore)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_semaphore(device, handle, nullptr)}
        ->std::same_as<void>;
};

/**
 * Provides semaphore creation from a borrowed command implementation.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @return Deferred semaphore creation.
 */
template <class TApi>
[[nodiscard]] constexpr auto create_io(std::reference_wrapper<TApi> api, device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace io = fnfelt::monad::io;

    // Callable providing an owned binary semaphore with its device retained.
    auto create_semaphore_with_device =
        std::bind_front(detail::io_action<TApi>, api, std::move(device));

    // IO providing semaphore ownership or the original Vulkan failure.
    return io::create<"vk_create_semaphore"_ss>(std::move(create_semaphore_with_device));
}

/**
 * Plans creation of an owned binary semaphore.
 *
 * Binary semaphores begin unsignaled. Keep the borrowed API alive through cleanup, complete
 * all submitted batches using the semaphore, and externally synchronize host access before
 * final release.
 *
 * @tparam TEnvironment Execution capabilities needed to create and release a semaphore.
 * @param device Retained logical device.
 * @return Reusable ReaderIO providing ownership or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing semaphore creation with the logical device retained.
    auto create_semaphore =
        std::bind_front(detail::reader_io_action<TEnvironment>, std::move(device));

    // ReaderIO providing an owned binary semaphore.
    return reader_io::create<"vk_create_semaphore"_ss, TEnvironment>(std::move(create_semaphore));
}
}  // namespace vk_create_semaphore
}  // namespace vulkandemo::vulkan
