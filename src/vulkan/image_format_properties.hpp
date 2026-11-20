// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/image_format_properties.hpp
 *
 * Deferred image-format support discovery.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/image_format_properties.hpp"

namespace vulkandemo::vulkan
{
/** Deferred image-format support discovery. */
namespace vk_get_physical_device_image_format_properties
{
/** Commands needed to inspect image-format support. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkPhysicalDevice device,
             VkFormat format,
             VkImageType type,
             VkImageTiling tiling,
             VkImageUsageFlags usage,
             VkImageCreateFlags flags,
             VkImageFormatProperties * properties)
{
    {execution_environment.api.get().vk_get_physical_device_image_format_properties(
         device, format, type, tiling, usage, flags, properties)}
        ->std::same_as<VkResult>;
};

/**
 * Plans a support query for the exact image description.
 *
 * The parent instance and borrowed API must outlive execution. Unsupported formats remain
 * Vulkan failures so the consuming workflow can assign an appropriate domain meaning.
 *
 * @param device Borrowed physical device.
 * @param format Image format.
 * @param type Image dimensionality.
 * @param tiling Image memory layout.
 * @param usage Required image usages.
 * @param flags Image creation flags.
 * @return Reusable ReaderIO providing support limits or the original Vulkan failure.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(
    VkPhysicalDevice device,
    VkFormat format,
    VkImageType type,
    VkImageTiling tiling,
    VkImageUsageFlags usage,
    VkImageCreateFlags flags)
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // Action providing the exact image-format query from the borrowed command API.
    auto get_image_format_properties = std::bind_front(
        detail::reader_io_action<TEnvironment>, device, format, type, tiling, usage, flags);

    // ReaderIO providing an owned snapshot on every execution.
    return reader_io::create<"vk_get_physical_device_image_format_properties"_ss, TEnvironment>(
        std::move(get_image_format_properties));
}
}  // namespace vk_get_physical_device_image_format_properties
}  // namespace vulkandemo::vulkan
