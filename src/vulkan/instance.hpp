// vulkanisedfelt
// SPDX-License-Identifier: MIT
// Copyright 2026 David Feltell
/**
 * @file vulkan/instance.hpp
 *
 * Deferred creation of a minimal Vulkan instance.
 */
#pragma once

#include <concepts>
#include <functional>
#include <utility>

#include <vulkan/vulkan_core.h>

#include <fnfelt/monad/reader_io.hpp>
#include <immer/array.hpp>

#include "./extension_types.hpp"
#include "./instance_version.hpp"
#include "./renderer_errors.hpp"
#include "detail/instance.hpp"

namespace vulkandemo::vulkan
{
/** Deferred creation of a minimal Vulkan instance. */
namespace vk_create_instance
{
/** Commands needed to acquire and release an instance. */
template <class TEnvironment>
concept environment = vk_enumerate_instance_version::environment<TEnvironment> &&
    requires(TEnvironment const & execution_environment,
             VkInstanceCreateInfo const * info,
             VkAllocationCallbacks const * allocator,
             VkInstance * instance)
{
    {execution_environment.api.get().vk_create_instance(info, allocator, instance)}
        ->std::same_as<VkResult>;
    {execution_environment.api.get().vk_destroy_instance(*instance, allocator)}->std::same_as<void>;
};

/**
 * Plans a Vulkan 1.1 instance with the requested extensions and default allocation.
 *
 * Instance support is checked before creation; unsupported versions return their actual and
 * required API versions. The environment exposes an api reference_wrapper supporting command
 * lookup, instance creation and destruction.
 * Its API must remain alive through execution and final instance release.
 *
 * @tparam TEnvironment Capabilities supplied when building the action.
 * @param extension_names Owned extension names.
 * @return Reusable ReaderIO producing an instance owner or renderer error.
 */
template <environment TEnvironment>
[[nodiscard]] constexpr auto create_reader_io(immer::array<extension_name> extension_names = {})
{
    using fnfelt::literals::operator""_ss;
    namespace reader_io = fnfelt::monad::reader_io;

    // ReaderIO providing the instance implementation's API version.
    auto instance_version = vk_enumerate_instance_version::create_reader_io<TEnvironment>();

    // ReaderIO providing version support with renderer-domain query failures.
    auto version_with_renderer_errors = reader_io::transform_error<"instance_version_error"_ss>(
        std::move(instance_version), renderer_error_from_vulkan_failure);

    // ReaderIO providing successful baseline validation or a descriptive version error.
    auto supported_version = reader_io::transform<"require_instance_api_version"_ss>(
        std::move(version_with_renderer_errors), detail::require_instance_api_version);

    // Continuation providing native instance creation only after version validation succeeds.
    auto create_instance = std::bind_front(
        detail::create_native_instance::create_reader_io<TEnvironment>, std::move(extension_names));

    // ReaderIO providing a supported instance owner or the original validation/acquisition error.
    return reader_io::and_then<"create_supported_instance"_ss>(
        std::move(supported_version), std::move(create_instance));
}
}  // namespace vk_create_instance
}  // namespace vulkandemo::vulkan
