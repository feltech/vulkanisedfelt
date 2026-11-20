// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/detail/headless_device.hpp
 *
 * Composition of headless device acquisition and queue retrieval.
 */
#pragma once

#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "../device.hpp"
#include "../device_queue.hpp"
#include "../headless_device_types.hpp"
#include "../managed_handles_types.hpp"
#include "../physical_device_selection_types.hpp"
#include "../queue_types.hpp"
#include "../renderer_errors.hpp"

namespace vulkandemo::vulkan::create_headless_device
{
/** Internal headless logical-device acquisition and queue-retrieval steps. */
namespace detail
{
/**
 * Retains a logical device alongside its borrowed physical device and queue.
 *
 * @param physical_device Selected physical device.
 * @param queue_family_index Selected queue family.
 * @param device Logical device owning the queue.
 * @param queue Borrowed queue handle.
 * @return Owned headless device context.
 */
constexpr auto make_headless_device(
    VkPhysicalDevice physical_device,
    queue_family_index queue_family_index,
    device_ptr device,
    VkQueue queue) -> HeadlessDevice
{
    return {std::move(device), physical_device, queue_family_index, queue};
}

/** Queue retrieval and ownership retention for a created headless device. */
namespace get_headless_device_queue
{
/**
 * Retrieves the created device's queue and preserves its owner.
 *
 * @tparam TEnvironment Execution environment type.
 * @param physical_device Selected physical device.
 * @param queue_family_index Selected queue family.
 * @param device Acquired logical device.
 * @return ReaderIO providing the owned device and borrowed queue.
 */
template <class TEnvironment>
constexpr auto create_reader_io(
    VkPhysicalDevice physical_device, queue_family_index queue_family_index, device_ptr device)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing queue zero from the created device's selected family.
    auto retrieve_queue = vk_get_device_queue::create_reader_io<TEnvironment>(
        device, queue_family_index, queue_index{0});

    // Transformer providing the acquired device owner alongside its borrowed handles.
    auto retain_device = std::bind_front(
        make_headless_device, physical_device, queue_family_index, std::move(device));

    // ReaderIO providing the completed headless device context.
    return reader_io::transform<"retain_headless_device_queue"_ss>(
        std::move(retrieve_queue), std::move(retain_device));
}
}  // namespace get_headless_device_queue

/** Logical-device acquisition and queue retrieval for a selected physical device. */
namespace create_selected_headless_device
{
/**
 * Creates a logical device and retrieves its requested queue.
 *
 * @tparam TEnvironment Execution environment type.
 * @param selected Suitable physical device with retained instance.
 * @return ReaderIO providing the completed device context or creation failure.
 */
template <class TEnvironment>
constexpr auto create_reader_io(SelectedPhysicalDevice selected)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing a device owner for the selected physical device and queue family.
    auto create_device = vk_create_device::create_reader_io<TEnvironment>(
        std::move(selected.instance),
        selected.physical_device,
        immer::array{selected.queue_family_index});

    // ReaderIO providing the acquired device or a renderer-domain creation failure.
    auto acquire_device = reader_io::transform_error<"headless_device_creation_error"_ss>(
        std::move(create_device), renderer_error_from_vulkan_failure);

    // Continuation providing the acquired device and its requested queue.
    auto retrieve_queue = std::bind_front(
        get_headless_device_queue::create_reader_io<TEnvironment>,
        selected.physical_device,
        selected.queue_family_index);

    // ReaderIO providing the complete context, bypassing queue retrieval on errors or stops.
    return reader_io::and_then<"get_headless_device_queue"_ss>(
        std::move(acquire_device), std::move(retrieve_queue));
}
}  // namespace create_selected_headless_device
}  // namespace detail
}  // namespace vulkandemo::vulkan::create_headless_device
