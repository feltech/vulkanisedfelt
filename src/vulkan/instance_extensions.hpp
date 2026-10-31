// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/instance_extensions.hpp
 *
 * Deferred enumeration of global Vulkan instance extensions.
 */
#pragma once

#include <concepts>
#include <cstdint>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>

#include "../backend/detail/api.hpp"
#include "detail/instance_extensions.hpp"

namespace vulkandemo::vulkan
{
/** Deferred enumeration of global Vulkan instance extensions. */
namespace vk_enumerate_instance_extension_properties
{
/** Commands needed to enumerate instance extensions. */
template <class TEnvironment>
concept environment = backend::detail::api_environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             char const * layer,
             std::uint32_t * count,
             VkExtensionProperties * properties)
{
    {execution_environment.api.get().vk_enumerate_instance_extension_properties(
         layer, count, properties)}
        ->std::same_as<VkResult>;
};

/**
 * Plans global extension enumeration with at most three count/fill attempts.
 *
 * Incomplete queries and oversized reported counts retry; exhaustion returns VK_INCOMPLETE.
 * The API borrowed through the environment's api reference_wrapper must outlive execution.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @return Reusable ReaderIO producing immutable properties or Vulkan error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io()
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO producing an owned instance extension snapshot or query failure.
    return reader_io::create<"vk_enumerate_instance_extension_properties"_ss, TEnvironment>(
        detail::reader_io_action<TEnvironment>);
}
}  // namespace vk_enumerate_instance_extension_properties
}  // namespace vulkandemo::vulkan
