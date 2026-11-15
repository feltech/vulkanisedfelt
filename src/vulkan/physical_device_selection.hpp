// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/physical_device_selection.hpp
 *
 * Physical-device ranking, discovery and selection.
 */
#pragma once

#include <functional>
#include <optional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "../text/string.hpp"
#include "./device_extensions.hpp"
#include "./errors.hpp"
#include "./managed_handles_types.hpp"
#include "./physical_device_properties.hpp"
#include "./physical_device_selection_types.hpp"
#include "./physical_devices.hpp"
#include "./physical_devices_types.hpp"
#include "./queue_family_properties.hpp"
#include "./renderer_errors.hpp"
#include "./surface_support.hpp"
#include "detail/physical_device_selection.hpp"

namespace vulkandemo::vulkan
{
/**
 * Ranks discrete GPUs ahead of other physical-device types.
 *
 * Entries retain their original indices and snapshot order. Ranking does not establish suitability.
 *
 * @param properties Physical-device property snapshots.
 * @return Scores of zero for discrete GPUs and one for every other type.
 */
[[nodiscard]] auto score_physical_devices(
    immer::array<VkPhysicalDeviceProperties> const & properties)
    -> immer::array<PhysicalDeviceScore>;

/**
 * Selects the first entry with the lowest supplied score.
 *
 * @param scores Physical-device policy scores.
 * @return Original device index, or an empty value when no scores are supplied.
 */
[[nodiscard]] auto select_physical_device(immer::array<PhysicalDeviceScore> const & scores)
    -> std::optional<physical_device_index>;

/** Deferred discovery and selection of a suitable headless physical device. */
namespace select_headless_physical_device
{
/** Commands needed to discover a suitable headless physical device. */
template <class TEnvironment>
concept environment = vk_enumerate_physical_devices::environment<TEnvironment> &&
    vk_get_physical_device_properties::environment<TEnvironment> &&
    vk_get_physical_device_queue_family_properties::environment<TEnvironment> &&
    vk_enumerate_device_extension_properties::environment<TEnvironment>;

/**
 * Discovers and selects a Vulkan 1.1 device satisfying queue and extension requirements.
 *
 * Device assessments and their independent capability queries may overlap. All assessments finish
 * before any stop takes precedence over errors; otherwise the first error in enumeration order
 * wins. The execution API must outlive outstanding queries. The instance deleter's API must outlive
 * all retained instance owners.
 *
 * @tparam TEnvironment Execution environment type.
 * @param instance Nonempty owner of a live parent instance.
 * @param required_queue_flags Required queue capabilities.
 * @param required_extension_names Required complete extension names.
 * @return Reusable ReaderIO returning a selection or discovery error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    instance_ptr instance,
    VkQueueFlags required_queue_flags,
    immer::array<text::String> required_extension_names = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the physical devices belonging to the retained instance.
    auto enumerate_physical_devices =
        vk_enumerate_physical_devices::create_reader_io<TEnvironment>(instance.get());

    // ReaderIO providing device handles or a renderer-domain enumeration failure.
    auto enumeration = reader_io::transform_error<"physical_device_enumeration_error"_ss>(
        std::move(enumerate_physical_devices), renderer_error_from_vulkan_failure);

    // Continuation providing a suitable-device selection ReaderIO for the enumerated handles.
    auto select_device = std::bind_front(
        detail::select_from_enumerated_devices::create_reader_io<TEnvironment>,
        std::move(instance),
        required_queue_flags,
        std::move(required_extension_names));

    // ReaderIO providing the best suitable device or a discovery failure.
    return reader_io::and_then<"discover_headless_physical_device"_ss>(
        std::move(enumeration), std::move(select_device));
}
}  // namespace select_headless_physical_device

/** Deferred discovery and selection of a suitable presentation physical device. */
namespace select_presentation_physical_device
{
/** Commands needed to discover a graphics and presentation device. */
template <class TEnvironment>
concept environment = select_headless_physical_device::environment<TEnvironment> &&
    vk_get_physical_device_surface_support_khr::environment<TEnvironment>;

/**
 * Discovers a Vulkan 1.1 graphics and presentation device supporting the swapchain extension.
 *
 * The surface and instance must share the same parent Vulkan instance. All independent assessments
 * finish before any stop takes precedence over errors; otherwise the first error in enumeration
 * order wins. The borrowed API and main-thread cleanup context must outlive retained owners and
 * outstanding queries.
 * Surface formats, present modes and swapchain creation are separate operations.
 *
 * @tparam TEnvironment Execution environment type.
 * @param instance Nonempty parent instance owner.
 * @param surface Nonempty surface owner from that instance.
 * @param required_extension_names Additional required complete extension names.
 * @return Reusable ReaderIO producing an owning selection or discovery error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    instance_ptr instance,
    surface_ptr surface,
    immer::array<text::String> required_extension_names = {})
{
    // GCC currently rejects preconditions on this deduced-return factory.
    contract_assert(instance.get() != VK_NULL_HANDLE && surface.get() != VK_NULL_HANDLE);

    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing handles belonging to the retained instance.
    auto enumeration = reader_io::transform_error<"presentation_device_enumeration_error"_ss>(
        vk_enumerate_physical_devices::create_reader_io<TEnvironment>(instance.get()),
        renderer_error_from_vulkan_failure);

    // Continuation providing swapchain-aware assessments for the enumerated devices.
    auto select_device = std::bind_front(
        detail::select_from_presentation_devices::create_reader_io<TEnvironment>,
        std::move(instance),
        std::move(surface),
        std::move(required_extension_names));

    // ReaderIO providing the selected device and both parent lifetimes.
    return reader_io::and_then<"discover_presentation_physical_device"_ss>(
        std::move(enumeration), std::move(select_device));
}
}  // namespace select_presentation_physical_device
}  // namespace vulkandemo::vulkan
