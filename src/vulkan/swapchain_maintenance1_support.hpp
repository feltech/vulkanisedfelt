// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/swapchain_maintenance1_support.hpp
 *
 * Deferred discovery of a device's compatible maintenance1 extension and feature.
 */
#pragma once

#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "./device_extensions.hpp"
#include "./presentation_instance_types.hpp"
#include "./swapchain_maintenance1_features.hpp"
#include "detail/swapchain_maintenance1_support.hpp"

namespace vulkandemo::vulkan
{
/** Owned-instance feature observation following device extension enumeration. */
namespace discover_swapchain_maintenance1_feature_support
{
/** Commands needed to observe maintenance1 feature support from enumerated extensions. */
template <class TEnvironment>
concept environment = query_swapchain_maintenance1_feature::environment<TEnvironment>;

/**
 * Plans the owned-instance feature observation following extension enumeration.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param instance Parent instance and enabled names.
 * @param physical_device Borrowed device belonging to the instance.
 * @param device_extensions Advertised device extension properties.
 * @return ReaderIO providing device eligibility and retaining its parent through execution.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationInstance instance,
    VkPhysicalDevice physical_device,
    immer::array<VkExtensionProperties> device_extensions)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    // GCC does not support preconditions on this deduced-return factory.
    contract_assert(instance.instance != nullptr && physical_device != VK_NULL_HANDLE);

    // Action providing an owned-instance IO after the execution API is supplied.
    auto query = std::bind_front(
        detail::reader_io_action<TEnvironment>,
        std::move(instance),
        physical_device,
        std::move(device_extensions));

    // ReaderIO providing a supported extension name or an ordinary unsupported outcome.
    return reader_io::create<"discover_swapchain_maintenance1_feature_support"_ss, TEnvironment>(
        std::move(query));
}
}  // namespace discover_swapchain_maintenance1_feature_support

/** Deferred discovery of a device's compatible maintenance1 extension and feature. */
namespace discover_swapchain_maintenance1_support
{
/** Commands needed to discover device maintenance1 support. */
template <class TEnvironment>
concept environment = vk_enumerate_device_extension_properties::environment<TEnvironment> &&
    discover_swapchain_maintenance1_feature_support::environment<TEnvironment>;

/**
 * Plans maintenance1 eligibility discovery for a physical device and its parent instance.
 *
 * The physical device must belong to the supplied instance. The executed IO retains that
 * instance; the borrowed API must outlive execution. Discovery does not enable a device feature
 * or extension. Missing support is successful absence, not a native failure or cancellation.
 *
 * @tparam TEnvironment Execution capabilities.
 * @param instance Owned parent instance and its enabled extension names.
 * @param physical_device Borrowed physical device.
 * @return ReaderIO providing an optional supported extension name, stop, or native query error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    PresentationInstance instance, VkPhysicalDevice physical_device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;
    // GCC does not support preconditions on this deduced-return factory.
    contract_assert(instance.instance != nullptr && physical_device != VK_NULL_HANDLE);

    // ReaderIO providing advertised device extensions or their original native failure.
    auto extensions =
        vk_enumerate_device_extension_properties::create_reader_io<TEnvironment>(physical_device);

    // Continuation providing the owned feature query only after successful enumeration.
    auto discover_feature = std::bind_front(
        discover_swapchain_maintenance1_feature_support::create_reader_io<TEnvironment>,
        std::move(instance),
        physical_device);

    // ReaderIO providing a complete supported path or ordinary absence of device eligibility.
    return reader_io::and_then<"discover_device_swapchain_maintenance1"_ss>(
        std::move(extensions), std::move(discover_feature));
}
}  // namespace discover_swapchain_maintenance1_support
}  // namespace vulkandemo::vulkan
