// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/physical_device_properties.hpp
 *
 * Implementation of Vulkan physical device properties operations.
 */
#pragma once

#include <functional>
#include <type_traits>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/io.hpp>

namespace vulkandemo::vulkan::vk_get_physical_device_properties
{
/** Internal actions for physical-device property queries. */
namespace detail
{
/**
 * Retrieves an owned physical device property snapshot.
 *
 * @tparam TApi Command implementation type.
 * @param api Borrowed command implementation.
 * @param physical_device Borrowed physical device.
 * @return Physical device properties.
 */
template <class TApi>
constexpr auto io_action(std::reference_wrapper<TApi> api, VkPhysicalDevice physical_device)
    -> VkPhysicalDeviceProperties
{
    VkPhysicalDeviceProperties properties{};
    api.get().vk_get_physical_device_properties(physical_device, &properties);
    return properties;
}

/**
 * Supplies the API to deferred property retrieval.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Borrowed physical device.
 * @param environment Execution capabilities.
 * @return Deferred property query.
 */
template <class TEnvironment>
constexpr auto reader_io_action(VkPhysicalDevice physical_device, TEnvironment const & environment)
{
    using fnfelt::literals::operator""_ss;
    using api_type = typename std::remove_cvref_t<decltype(environment.api)>::type;
    namespace io = fnfelt::monad::io;

    // Callable to retrieve an owned snapshot of the device's properties.
    auto query_properties = std::bind_front(io_action<api_type>, environment.api, physical_device);

    // IO producing the property snapshot.
    return io::create<"vk_get_physical_device_properties"_ss>(std::move(query_properties));
}
}  // namespace detail
}  // namespace vulkandemo::vulkan::vk_get_physical_device_properties
