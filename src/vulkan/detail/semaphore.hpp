// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/semaphore.hpp
 *
 * Creation of owned binary semaphores.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>
#include <fnfelt/result.hpp>

#include "../errors.hpp"
#include "../managed_handles.hpp"
#include "../managed_handles_types.hpp"

namespace vulkandemo::vulkan::vk_create_semaphore
{
/** Internal actions for binary semaphore creation. */
namespace detail
{
/**
 * Executes binary semaphore creation as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @return Owned semaphore or the original creation failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, device_ptr device)
    -> vulkan_result<semaphore_ptr> pre(device != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<semaphore_ptr>;
    VkSemaphoreCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore handle = VK_NULL_HANDLE;
    VkResult status = api.get().vk_create_semaphore(device.get(), &info, nullptr, &handle);
    if (status != VK_SUCCESS)
    {
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::create_semaphore, status});
    }
    return result::success<result_type>(make_semaphore_ptr(handle, std::move(device), api.get()));
}

/**
 * Provides semaphore creation from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred semaphore creation.
 */
template <class TEnvironment>
constexpr auto reader_io_action(device_ptr device, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing an owned binary semaphore with its device retained.
    auto create_semaphore_with_device =
        std::bind_front(io_action<api_type>, execution_environment.api, std::move(device));

    // IO providing semaphore ownership or the original Vulkan failure.
    return io::create<"vk_create_semaphore"_ss>(std::move(create_semaphore_with_device));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_create_semaphore
