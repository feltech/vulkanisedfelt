// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/presentation_device.hpp
 *
 * Composition of presentation device acquisition and queue retrieval.
 */
#pragma once

#include <functional>
#include <optional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "../../text/string.hpp"
#include "../device.hpp"
#include "../device_queue.hpp"
#include "../errors.hpp"
#include "../managed_handles_types.hpp"
#include "../physical_device_selection_types.hpp"
#include "../presentation_device_types.hpp"
#include "../queue_family_selection_types.hpp"
#include "../queue_types.hpp"
#include "../renderer_errors.hpp"

namespace vulkandemo::vulkan::create_presentation_device
{
/** Internal presentation-device acquisition and queue-retrieval steps. */
namespace detail
{
/**
 * Provides unique device extension names including swapchain support.
 *
 * @param required_extension_names Additional required extension names.
 * @return Swapchain followed by distinct additional names in their supplied order.
 */
auto presentation_device_extension_names(immer::array<text::String> required_extension_names)
    -> immer::array<text::String>;

/**
 * Retains the device and surface alongside their borrowed queue handles.
 *
 * @param surface Presentation surface owner.
 * @param physical_device Selected physical device.
 * @param queue_families Selected graphics and presentation families.
 * @param device Acquired device owner.
 * @param graphics_queue Borrowed graphics queue.
 * @param present_queue Borrowed presentation queue.
 * @return Owned presentation device context.
 */
constexpr auto make_presentation_device(
    surface_ptr surface,
    VkPhysicalDevice physical_device,
    PresentationQueueFamilies queue_families,
    device_ptr device,
    VkQueue graphics_queue,
    VkQueue present_queue) -> PresentationDevice
{
    return {
        std::move(surface),
        std::move(device),
        physical_device,
        queue_families,
        graphics_queue,
        present_queue};
}

/** Graphics and presentation queue retrieval with retained device and surface ownership. */
namespace get_presentation_device_queues
{
/**
 * Retrieves the created device's graphics and presentation queues.
 *
 * @tparam TEnvironment Execution environment type.
 * @param surface Presentation surface owner.
 * @param physical_device Selected physical device.
 * @param queue_families Selected graphics and presentation families.
 * @param device Acquired device owner.
 * @return ReaderIO providing both queues and their retained owners.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    surface_ptr surface,
    VkPhysicalDevice physical_device,
    PresentationQueueFamilies queue_families,
    device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing queue zero for both roles, collected in graphics/presentation order.
    auto retrieve_queues = reader_io::sequence<"get_presentation_device_queues"_ss, TEnvironment>(
        vk_get_device_queue::create_reader_io<TEnvironment>(
            device, queue_families.graphics_family_index, queue_index{0}),
        vk_get_device_queue::create_reader_io<TEnvironment>(
            device, queue_families.present_family_index, queue_index{0}));

    // Transformer providing the device and surface owners alongside both queue roles.
    auto retain_queues = std::bind_front(
        make_presentation_device,
        std::move(surface),
        physical_device,
        queue_families,
        std::move(device));

    // ReaderIO providing both queue roles with their retained owners.
    return reader_io::transform<"retain_presentation_device_queues"_ss>(
        std::move(retrieve_queues), std::move(retain_queues));
}
}  // namespace get_presentation_device_queues

/** Selected logical-device acquisition and queue-role retrieval. */
namespace create_selected_presentation_device
{
/**
 * Creates a swapchain-enabled logical device and retrieves both requested queues.
 *
 * @tparam TEnvironment Execution environment type.
 * @param extension_names Complete device extension names.
 * @param selected Suitable physical device with retained instance and surface.
 * @return ReaderIO providing the device context or creation failure.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    immer::array<text::String> extension_names, SelectedPresentationPhysicalDevice selected)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing one queue per selected family with all required extensions enabled.
    auto create_device = vk_create_device::create_reader_io<TEnvironment>(
        std::move(selected.instance),
        selected.physical_device,
        immer::array{
            selected.queue_families.graphics_family_index,
            selected.queue_families.present_family_index},
        std::move(extension_names));

    // ReaderIO providing the device owner or a renderer-domain creation failure.
    auto acquire_device = reader_io::transform_error<"presentation_device_creation_error"_ss>(
        std::move(create_device), renderer_error_from_vulkan_failure);

    // Continuation providing both queues with the acquired device and selected surface.
    auto retrieve_queues = std::bind_front(
        get_presentation_device_queues::create_reader_io<TEnvironment>,
        std::move(selected.surface),
        selected.physical_device,
        selected.queue_families);

    // ReaderIO providing a complete context, bypassing queue retrieval after creation failure.
    return reader_io::and_then<"get_created_presentation_device_queues"_ss>(
        std::move(acquire_device), std::move(retrieve_queues));
}
}  // namespace create_selected_presentation_device
}  // namespace detail
}  // namespace vulkandemo::vulkan::create_presentation_device
