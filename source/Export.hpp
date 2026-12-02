///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include <utility>
#include <vector>
#include <Langulus/CppAPI/Material.hpp>
#include <Langulus/CppAPI/Image.hpp>
#include <Langulus/Factory.hpp>
#include <Langulus/CppAPI/Graphics.hpp>
#include <Langulus/CppAPI/Platform.hpp>
#include <Langulus/Math/Color.hpp>
#include <Langulus/Math/Level.hpp>
#include <Langulus/Math/Vector.hpp>
#include <Langulus/Math/Range.hpp>

using namespace Langulus;
using namespace Math;
namespace ShaderStage = Things::ShaderStage;
using Things::ImageView;
using Offset = ::std::size_t;
using Size   = ::std::size_t;
using Count  = ::std::size_t;

/// LOCAL (not upstream): Langulus/Math/Blend.hpp is stale on wip (includes a
/// missing header); the module only needs the blend mode values.
struct BlendMode {
   using Type = uint8_t;
   enum Enum : Type { None = 0, Threshold = 1, Alpha = 2, Add = 3, Multiply = 4, Counter };
   Type mMode {Enum::None};
   constexpr BlendMode() noexcept = default;
   constexpr BlendMode(Type value) noexcept : mMode {value} {}
   constexpr bool operator == (BlendMode const&) const noexcept = default;
};

/// LOCAL (not upstream): producers/set elements are const on wip, while
/// this module was written against mutable ones.
template<class T>
constexpr T* Mut(T const* p) noexcept { return const_cast<T*>(p); }

/// LOCAL (not upstream): Own<> on wip propagates const to the pointee and no
/// longer has Reset(); Vulkan handles are opaque, so keep the old semantics.
template<class T>
struct VkOwn {
   T mValue {};

   constexpr VkOwn() noexcept = default;
   constexpr VkOwn(T value) noexcept : mValue {value} {}
   constexpr VkOwn(VkOwn const&) noexcept = default;
   constexpr VkOwn(VkOwn&& other) noexcept
      : mValue {::std::exchange(other.mValue, T {})} {}

   constexpr VkOwn& operator = (VkOwn const&) noexcept = default;
   constexpr VkOwn& operator = (VkOwn&& other) noexcept {
      mValue = ::std::exchange(other.mValue, T {});
      return *this;
   }
   constexpr VkOwn& operator = (T value) noexcept {
      mValue = value;
      return *this;
   }

   constexpr T& Get() noexcept { return mValue; }
   constexpr T const& Get() const noexcept { return mValue; }
   constexpr void Reset() noexcept { mValue = T {}; }
   constexpr bool IsValid() const noexcept { return mValue != T {}; }
   constexpr operator T () const noexcept { return mValue; }
   constexpr explicit operator bool () const noexcept { return IsValid(); }
};

using LevelRange = TRange<TVector<Level, 1>>;

struct Vulkan;
struct VulkanMemory;
struct VulkanRenderer;
struct VulkanLayer;
struct VulkanCamera;
struct VulkanLight;
struct VulkanRenderable;
struct VulkanPipeline;
struct VulkanGeometry;
struct VulkanTexture;
struct VulkanShader;

#if 1
   #define VERBOSE_VULKAN_ENABLED() 1
   #define VERBOSE_VULKAN(...)      Logger::Verbose(this, __VA_ARGS__)
   #define VERBOSE_VULKAN_TAB(...)  const auto tab = Logger::VerboseTab(this, __VA_ARGS__)
#else
   #define VERBOSE_VULKAN_ENABLED() 0
   #define VERBOSE_VULKAN(...)      LANGULUS(NOOP)
   #define VERBOSE_VULKAN_TAB(...)  LANGULUS(NOOP)
#endif

///                                                                           
///   Vulkan begins its existence here                                        
#include <vulkan/vulkan_core.h>

using Shader          = VkPipelineShaderStageCreateInfo;
using VertexInput     = VkPipelineVertexInputStateCreateInfo;
using VertexAssembly  = VkPipelineInputAssemblyStateCreateInfo;
using VertexBinding   = VkVertexInputBindingDescription;
using VertexAttribute = VkVertexInputAttributeDescription;
using UBOLayout       = VkDescriptorSetLayout;
using TextureList     = TMapUnsorted<TMeta, const VulkanTexture*>;
using FrameViews      = ::std::vector<VkImageView>;  // LOCAL: TMany rejects incomplete handle types
using FrameBuffers    = ::std::vector<VkFramebuffer>;
using CmdBuffers      = ::std::vector<VkCommandBuffer>;
using TokenSet        = ::std::vector<const char*>;
using QueueFamilies   = TMany<uint32_t>;

constexpr uint32_t VK_INDEFINITELY = ::std::numeric_limits<uint32_t>::max();

/// These calls must be implemented for each OS individually                  
bool CreateNativeVulkanSurfaceKHR(const VkInstance&, Things::Window const*, VkSurfaceKHR&);

[[nodiscard]] auto GetRequiredExtensions() -> TokenSet;
[[nodiscard]] auto AsVkIndexType(DMeta) -> VkIndexType;
[[nodiscard]] auto AsVkFormat(DMeta, bool reverse = false) -> VkFormat;
[[nodiscard]] auto VkFormatToDMeta(const VkFormat&, bool& reverse) -> DMeta;
[[nodiscard]] constexpr auto AsVkStage(ShaderStage::Enum) noexcept -> VkShaderStageFlagBits;
[[nodiscard]] auto AsVkPrimitive(DMeta) -> VkPrimitiveTopology;
[[nodiscard]] auto AnyColorToVector(const Many&) -> RGBAf;

#include "Common.inl"

// LOCAL (not upstream): reflect member-function verbs as abilities
#include <Langulus/LocalMemberAbilities.hpp>
