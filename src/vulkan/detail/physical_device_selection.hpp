// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/physical_device_selection.hpp
 *
 * Implementation of headless physical-device discovery.
 */
#pragma once

// IWYU pragma: private, include "src/vulkan/physical_device_selection.hpp"

#include <concepts>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "../../text/string.hpp"
#include "../device_extensions.hpp"
#include "../errors.hpp"
#include "../managed_handles_types.hpp"
#include "../physical_device_properties.hpp"
#include "../physical_device_selection_types.hpp"
#include "../queue_family_properties.hpp"
#include "../queue_types.hpp"

namespace vulkandemo::vulkan::select_headless_physical_device
{
/** Internal headless physical-device discovery and assessment steps. */
namespace detail
{
/// Owned suitability facts for one enumerated device.
struct PhysicalDeviceAssessment
{
    /// Properties used for ranking.
    VkPhysicalDeviceProperties properties;
    /// Suitable queue, if any.
    std::optional<vulkan::queue_family_index> queue_family_index;
    /// Whether all required extension names are available.
    bool has_required_extensions;
};
/// Outcome of assessing one device.
using physical_device_assessment_result = vulkan_result<PhysicalDeviceAssessment>;

/** Successful independent headless capability snapshots. */
using physical_device_query_values = std::tuple<
    VkPhysicalDeviceProperties,
    immer::array<VkQueueFamilyProperties>,
    immer::array<VkExtensionProperties>>;

/**
 * Sequences headless query outcomes into successful snapshots.
 *
 * @param properties Device ranking properties.
 * @param queues Available queue families.
 * @param extensions Extension-query outcome.
 * @return Owned snapshots or the unsuccessful extension-query outcome.
 */
auto sequence_physical_device_query_results(
    VkPhysicalDeviceProperties properties,
    immer::array<VkQueueFamilyProperties> queues,
    vulkan_result<immer::array<VkExtensionProperties>> extensions)
    -> vulkan_result<physical_device_query_values>;

/**
 * Checks successful headless capability snapshots.
 *
 * @param required_flags Required queue capabilities.
 * @param names Required complete extension names.
 * @param properties Device properties.
 * @param queues Available queue families.
 * @param extensions Available device extensions.
 * @return Headless suitability facts.
 */
auto assess_physical_device_suitability(
    VkQueueFlags required_flags,
    immer::array<text::String> const & names,
    VkPhysicalDeviceProperties const & properties,
    immer::array<VkQueueFamilyProperties> const & queues,
    immer::array<VkExtensionProperties> extensions) -> PhysicalDeviceAssessment;

/**
 * Selects a suitable candidate while preserving enumeration indices.
 *
 * @param instance Retained parent.
 * @param handles Handles in original enumeration order.
 * @param assessments Outcomes in original enumeration order.
 * @return Selection, any stop, or the first error in enumeration order.
 */
auto select_physical_device_from_assessments(
    instance_ptr const & instance,
    immer::array<VkPhysicalDevice> const & handles,
    immer::array<physical_device_assessment_result> assessments)
    -> physical_device_selection_result;

/** Independent capability queries and suitability assessment for one physical device. */
namespace assess_physical_device
{
/**
 * Collects independent queries for one device and assesses its suitability.
 *
 * @tparam TEnvironment Execution environment type.
 * @param flags Required queue capabilities.
 * @param names Owned required extension names.
 * @param handle Borrowed physical device.
 * @return ReaderIO producing suitability facts or a query failure.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    VkQueueFlags flags, immer::array<text::String> names, VkPhysicalDevice handle)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the device's properties, queue families, and extension-query outcome.
    auto resolve_physical_device_props =
        reader_io::sequence<"resolve_physical_device_props"_ss, TEnvironment>(
            vk_get_physical_device_properties::create_reader_io<TEnvironment>(handle),
            vk_get_physical_device_queue_family_properties::create_reader_io<TEnvironment>(handle),
            vk_enumerate_device_extension_properties::create_reader_io<TEnvironment>(handle));

    // ReaderIO providing successful snapshots or the unsuccessful extension-query outcome.
    auto query_values = reader_io::transform<"sequence_physical_device_query_results"_ss>(
        std::move(resolve_physical_device_props), sequence_physical_device_query_results);

    // Transformer providing suitability facts from the collected query outcomes.
    auto assess_suitability =
        std::bind_front(assess_physical_device_suitability, flags, std::move(names));

    // ReaderIO providing suitability facts or an unsuccessful query outcome.
    return reader_io::transform<"assess_physical_device"_ss>(
        std::move(query_values), std::move(assess_suitability));
}
}  // namespace assess_physical_device

/** Enumeration assessment and selection of a suitable headless physical device. */
namespace select_from_enumerated_devices
{
/**
 * Collects device assessments and selects a suitable device.
 *
 * @tparam TEnvironment Execution environment type.
 * @param instance Retained parent.
 * @param flags Required queue capabilities.
 * @param names Owned required extension names.
 * @param handles Enumerated physical devices.
 * @return ReaderIO producing the final selection.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    instance_ptr instance,
    VkQueueFlags flags,
    immer::array<text::String> names,
    immer::array<VkPhysicalDevice> handles)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Continuation providing an assessment ReaderIO for one physical device.
    auto assess_device = std::bind_front(
        assess_physical_device::create_reader_io<TEnvironment>, flags, std::move(names));

    // Transformer providing a suitable selection from the device assessments.
    auto select_device =
        std::bind_front(select_physical_device_from_assessments, std::move(instance), handles);

    // ReaderIO providing all device assessments in enumeration order.
    auto assess_physical_devices = reader_io::traverse<"probe_physical_devices"_ss, TEnvironment>(
        std::move(handles), std::move(assess_device));

    // ReaderIO providing the final selection, any stop, or the first assessment error.
    return reader_io::transform<"select_headless_physical_device"_ss>(
        std::move(assess_physical_devices), std::move(select_device));
}
}  // namespace select_from_enumerated_devices
}  // namespace detail
}  // namespace vulkandemo::vulkan::select_headless_physical_device
