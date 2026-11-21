// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/command_pool.hpp
 *
 * Creation of owned command pools.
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
#include "../queue_types.hpp"

namespace vulkandemo::vulkan::vk_create_command_pool
{
/** Internal actions for command-pool creation. */
namespace detail
{
/**
 * Executes command pool creation as an IO action.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param device Retained logical device.
 * @param queue_family Requested queue family.
 * @return Owned pool or the original creation failure.
 */
template <class TApi>
auto io_action(std::reference_wrapper<TApi> api, device_ptr device, queue_family_index queue_family)
    -> vulkan_result<command_pool_ptr> pre(device != nullptr)
{
    namespace result = fnfelt::result;
    using result_type = vulkan_result<command_pool_ptr>;
    VkCommandPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    info.queueFamilyIndex = value_of(queue_family);
    VkCommandPool handle = VK_NULL_HANDLE;
    VkResult status = api.get().vk_create_command_pool(device.get(), &info, nullptr, &handle);
    if (status != VK_SUCCESS)
    {
        return result::error<result_type>(
            VulkanFailure{FallibleVulkanOperation::create_command_pool, status});
    }
    return result::success<result_type>(
        make_command_pool_ptr(handle, std::move(device), api.get()));
}

/**
 * Provides command pool creation from borrowed execution capabilities.
 *
 * @tparam TEnvironment Execution capabilities type.
 * @param device Retained logical device.
 * @param queue_family Requested queue family.
 * @param execution_environment Borrowed command capabilities.
 * @return Deferred command pool creation.
 */
template <class TEnvironment>
constexpr auto reader_io_action(
    device_ptr device, queue_family_index queue_family, TEnvironment const & execution_environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(execution_environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable providing one pool with its logical device retained.
    auto create_pool = std::bind_front(
        io_action<api_type>, execution_environment.api, std::move(device), queue_family);

    // IO providing pool ownership or the original Vulkan failure.
    return io::create<"vk_create_command_pool"_ss>(std::move(create_pool));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_create_command_pool
