///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "Export.hpp"
#include <Langulus/Math/Primitive.hpp>
#include <Langulus/Primitives/TTriangle.hpp>
#include <Langulus/Primitives/TLine.hpp>


/// Convert a meta data to a VK index format                                  
///   @param meta - the type definition to convert                            
///   @return the vulkan format equivalent                                    
inline VkIndexType AsVkIndexType(DMeta meta) {
   if (meta.Is(MetaDataOf<uint32_t>()))
      return VK_INDEX_TYPE_UINT32;
   else if (meta.Is(MetaDataOf<uint16_t>()))
      return VK_INDEX_TYPE_UINT16;
   else if (meta.Is(MetaDataOf<uint8_t>()))
      return VK_INDEX_TYPE_UINT8_EXT;

   LglsError("Unsupported index type");
   return VK_INDEX_TYPE_MAX_ENUM;
}

inline DMeta VkFormatToDMeta(const VkFormat& type, bool& reverse);

/// Convert meta data to a VK color/depth format                              
///   @param type - the type definition to convert                            
///   @param reverse - whether to invert color definition                     
///   @return the vulkan format equivalent                                    
inline VkFormat AsVkFormat(DMeta type, bool reverse) {
   // LOCAL (not upstream): MetaData::CastsTo(other, count > 1) is a TODO on
   // wip and always fails, so first match the exact types VkFormatToDMeta
   // produces, which keeps AsVkFormat(VkFormatToDMeta(f)) == f.
   static constexpr VkFormat known[] {
      VK_FORMAT_D16_UNORM,
      VK_FORMAT_D32_SFLOAT,
      VK_FORMAT_R8_UNORM,
      VK_FORMAT_R16_UNORM,
      VK_FORMAT_R32_UINT,
      VK_FORMAT_R64_UINT,
      VK_FORMAT_R8_SNORM,
      VK_FORMAT_R16_SNORM,
      VK_FORMAT_R32_SINT,
      VK_FORMAT_R64_SINT,
      VK_FORMAT_R32_SFLOAT,
      VK_FORMAT_R64_SFLOAT,
      VK_FORMAT_R32G32_SFLOAT,
      VK_FORMAT_R64G64_SFLOAT,
      VK_FORMAT_R8G8B8_UNORM,
      VK_FORMAT_B8G8R8_UNORM,
      VK_FORMAT_R32G32B32_SFLOAT,
      VK_FORMAT_R64G64B64_SFLOAT,
      VK_FORMAT_R8G8B8A8_UNORM,
      VK_FORMAT_B8G8R8A8_UNORM,
      VK_FORMAT_R32G32B32A32_SFLOAT,
      VK_FORMAT_R64G64B64A64_SFLOAT,
      VK_FORMAT_R8G8_UNORM,
      VK_FORMAT_R16G16_UNORM,
      VK_FORMAT_R32G32_UINT,
      VK_FORMAT_R64G64_UINT,
      VK_FORMAT_R8G8_SNORM,
      VK_FORMAT_R16G16_SNORM,
      VK_FORMAT_R32G32_SINT,
      VK_FORMAT_R64G64_SINT,
      VK_FORMAT_R16G16B16_UNORM,
      VK_FORMAT_R32G32B32_UINT,
      VK_FORMAT_R64G64B64_UINT,
      VK_FORMAT_R8G8B8_SNORM,
      VK_FORMAT_R16G16B16_SNORM,
      VK_FORMAT_R32G32B32_SINT,
      VK_FORMAT_R64G64B64_SINT,
      VK_FORMAT_R16G16B16A16_UNORM,
      VK_FORMAT_R32G32B32A32_UINT,
      VK_FORMAT_R64G64B64A64_UINT,
      VK_FORMAT_R8G8B8A8_SNORM,
      VK_FORMAT_R16G16B16A16_SNORM,
      VK_FORMAT_R32G32B32A32_SINT,
      VK_FORMAT_R64G64B64A64_SINT,
   };
   for (auto format : known) {
      bool formatReverse = false;
      const auto meta = VkFormatToDMeta(format, formatReverse);
      if (meta and type.Is(meta) and formatReverse == reverse)
         return format;
   }

   switch (type.GetSize()) {
   case 1:
      if (type.CastsTo(MetaDataOf<uint8_t>(), 1, true))
         return VK_FORMAT_R8_UNORM;
      if (type.CastsTo(MetaDataOf<int8_t>(), 1, true))
         return VK_FORMAT_R8_SNORM;
      break;
   case 2:
      if (type.CastsTo(MetaDataOf<Depth16>(), 1, true))
         return VK_FORMAT_D16_UNORM;

      if (type.CastsTo(MetaDataOf<uint8_t>(), 2, true))
         return VK_FORMAT_R8G8_UNORM;
      if (type.CastsTo(MetaDataOf<int8_t>(), 2, true))
         return VK_FORMAT_R8G8_SNORM;

      if (type.CastsTo(MetaDataOf<uint16_t>(), 1, true))
         return VK_FORMAT_R16_UNORM;
      if (type.CastsTo(MetaDataOf<int16_t>(), 1, true))
         return VK_FORMAT_R16_SNORM;
      break;
   case 3:
      if (type.CastsTo(MetaDataOf<uint8_t>(), 3, true))
         return reverse ? VK_FORMAT_B8G8R8_UNORM : VK_FORMAT_R8G8B8_UNORM;
      if (type.CastsTo(MetaDataOf<int8_t>(), 3, true))
         return reverse ? VK_FORMAT_B8G8R8_SNORM : VK_FORMAT_R8G8B8_SNORM;
      break;
   case 4:
      if (type.CastsTo(MetaDataOf<Depth32>(), 1, true))
         return VK_FORMAT_D32_SFLOAT;

      if (type.CastsTo(MetaDataOf<float>(), 1, true))
         return VK_FORMAT_R32_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint8_t>(), 4, true))
         return reverse ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
      if (type.CastsTo(MetaDataOf<int8_t>(), 4, true))
         return reverse ? VK_FORMAT_B8G8R8A8_SNORM : VK_FORMAT_R8G8B8A8_SNORM;
      if (type.CastsTo(MetaDataOf<uint16_t>(), 2, true))
         return VK_FORMAT_R16G16_UNORM;
      if (type.CastsTo(MetaDataOf<int16_t>(), 2, true))
         return VK_FORMAT_R16G16_SNORM;

      if (type.CastsTo(MetaDataOf<uint32_t>(), 1, true))
         return VK_FORMAT_R32_UINT;
      if (type.CastsTo(MetaDataOf<int32_t>(), 1, true))
         return VK_FORMAT_R32_SINT;
      break;
   case 6:
      if (type.CastsTo(MetaDataOf<uint16_t>(), 3, true))
         return VK_FORMAT_R16G16B16_UNORM;
      if (type.CastsTo(MetaDataOf<int16_t>(), 3, true))
         return VK_FORMAT_R16G16B16_SNORM;
      break;
   case 8:
      if (type.CastsTo(MetaDataOf<float>(), 2, true))
         return VK_FORMAT_R32G32_SFLOAT;
      if (type.CastsTo(MetaDataOf<double>(), 1, true))
         return VK_FORMAT_R64_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint16_t>(), 4, true))
         return VK_FORMAT_R16G16B16A16_UNORM;
      if (type.CastsTo(MetaDataOf<int16_t>(), 4, true))
         return VK_FORMAT_R16G16B16A16_SNORM;

      if (type.CastsTo(MetaDataOf<uint32_t>(), 2, true))
         return VK_FORMAT_R32G32_UINT;
      if (type.CastsTo(MetaDataOf<int32_t>(), 2, true))
         return VK_FORMAT_R32G32_SINT;

      if (type.CastsTo(MetaDataOf<uint64_t>(), 1, true))
         return VK_FORMAT_R64_UINT;
      if (type.CastsTo(MetaDataOf<int64_t>(), 1, true))
         return VK_FORMAT_R64_SINT;
      break;
   case 12:
      if (type.CastsTo(MetaDataOf<float>(), 3, true))
         return VK_FORMAT_R32G32B32_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint32_t>(), 3, true))
         return VK_FORMAT_R32G32B32_UINT;
      if (type.CastsTo(MetaDataOf<int32_t>(), 3, true))
         return VK_FORMAT_R32G32B32_SINT;
      break;
   case 16:
      if (type.CastsTo(MetaDataOf<float>(), 4, true))
         return VK_FORMAT_R32G32B32A32_SFLOAT;
      if (type.CastsTo(MetaDataOf<double>(), 2, true))
         return VK_FORMAT_R64G64_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint32_t>(), 4, true))
         return VK_FORMAT_R32G32B32A32_UINT;
      if (type.CastsTo(MetaDataOf<int32_t>(), 4, true))
         return VK_FORMAT_R32G32B32A32_SINT;

      if (type.CastsTo(MetaDataOf<uint64_t>(), 2, true))
         return VK_FORMAT_R64G64_UINT;
      if (type.CastsTo(MetaDataOf<int64_t>(), 2, true))
         return VK_FORMAT_R64G64_SINT;
      break;
   case 24:
      if (type.CastsTo(MetaDataOf<double>(), 3, true))
         return VK_FORMAT_R64G64B64_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint64_t>(), 3, true))
         return VK_FORMAT_R64G64B64_UINT;
      if (type.CastsTo(MetaDataOf<int64_t>(), 3, true))
         return VK_FORMAT_R64G64B64_SINT;
      break;
   case 32:
      if (type.CastsTo(MetaDataOf<double>(), 4, true))
         return VK_FORMAT_R64G64B64A64_SFLOAT;

      if (type.CastsTo(MetaDataOf<uint64_t>(), 4, true))
         return VK_FORMAT_R64G64B64A64_UINT;
      if (type.CastsTo(MetaDataOf<int64_t>(), 4, true))
         return VK_FORMAT_R64G64B64A64_SINT;
      break;
   default:
      break;
   }

   LglsError("Unsupported format");
   return VK_FORMAT_UNDEFINED;
}

/// Convert vulkan format to meta data                                        
///   @param type - the vulkan format type                                    
///   @param reverse - whether or not reversal is required                    
///   @return the piception equivalent                                        
inline DMeta VkFormatToDMeta(const VkFormat& type, bool& reverse) {
   reverse = false;
   switch (type) {
      case VK_FORMAT_D16_UNORM:
         return MetaOf<Depth16>();
      case VK_FORMAT_D32_SFLOAT:
         return MetaOf<Depth32>();
      case VK_FORMAT_R8_UNORM:
         return MetaOf<Red8>();
      case VK_FORMAT_R16_UNORM: 
         return MetaOf<uint16_t>();
      case VK_FORMAT_R32_UINT: 
         return MetaOf<uint32_t>();
      case VK_FORMAT_R64_UINT: 
         return MetaOf<uint64_t>();
      case VK_FORMAT_R8_SNORM: 
         return MetaOf<int8_t>();
      case VK_FORMAT_R16_SNORM: 
         return MetaOf<int16_t>();
      case VK_FORMAT_R32_SINT: 
         return MetaOf<int32_t>();
      case VK_FORMAT_R64_SINT: 
         return MetaOf<int64_t>();
      case VK_FORMAT_R32_SFLOAT: 
         return MetaOf<Red32>();
      case VK_FORMAT_R64_SFLOAT: 
         return MetaOf<double>();
      case VK_FORMAT_R32G32_SFLOAT: 
         return MetaOf<Vec2f>();
      case VK_FORMAT_R64G64_SFLOAT: 
         return MetaOf<Vec2d>();
      // LOCAL (not upstream): only the B-first format is reversed; marking
      // both reversed made a B8G8R8_UNORM swapchain get a R8G8B8_UNORM view (R/B swap).
      case VK_FORMAT_R8G8B8_UNORM:
         return MetaOf<RGB>();
      case VK_FORMAT_B8G8R8_UNORM:
         reverse = true;
         return MetaOf<RGB>();
      case VK_FORMAT_R32G32B32_SFLOAT:   
         return MetaOf<RGB96>();
      case VK_FORMAT_R64G64B64_SFLOAT:   
         return MetaOf<Vec3d>();
      // LOCAL (not upstream): only the B-first format is reversed; marking
      // both reversed made a B8G8R8A8_UNORM swapchain get a R8G8B8A8_UNORM view (R/B swap).
      case VK_FORMAT_R8G8B8A8_UNORM:
         return MetaOf<RGBA>();
      case VK_FORMAT_B8G8R8A8_UNORM:
         reverse = true;
         return MetaOf<RGBA>();
      case VK_FORMAT_R32G32B32A32_SFLOAT:   
         return MetaOf<RGBA128>();
      case VK_FORMAT_R64G64B64A64_SFLOAT:   
         return MetaOf<Vec4d>();
      case VK_FORMAT_R8G8_UNORM:
         return MetaOf<Vec2u8>();
      case VK_FORMAT_R16G16_UNORM:
         return MetaOf<Vec2u16>();
      case VK_FORMAT_R32G32_UINT:
         return MetaOf<Vec2u32>();
      case VK_FORMAT_R64G64_UINT:
         return MetaOf<Vec2u64>();
      case VK_FORMAT_R8G8_SNORM:
         return MetaOf<Vec2i8>();
      case VK_FORMAT_R16G16_SNORM:
         return MetaOf<Vec2i16>();
      case VK_FORMAT_R32G32_SINT:
         return MetaOf<Vec2i32>();
      case VK_FORMAT_R64G64_SINT:
         return MetaOf<Vec2i64>();
      case VK_FORMAT_R16G16B16_UNORM:
         return MetaOf<Vec2u16>();
      case VK_FORMAT_R32G32B32_UINT:
         return MetaOf<Vec2u32>();
      case VK_FORMAT_R64G64B64_UINT:
         return MetaOf<Vec2u64>();
      case VK_FORMAT_R8G8B8_SNORM:
         return MetaOf<Vec3i8>();
      case VK_FORMAT_R16G16B16_SNORM:
         return MetaOf<Vec3i16>();
      case VK_FORMAT_R32G32B32_SINT:
         return MetaOf<Vec3i32>();
      case VK_FORMAT_R64G64B64_SINT:
         return MetaOf<Vec3i64>();
      case VK_FORMAT_R16G16B16A16_UNORM:
         return MetaOf<Vec4u16>();
      case VK_FORMAT_R32G32B32A32_UINT:
         return MetaOf<Vec4u32>();
      case VK_FORMAT_R64G64B64A64_UINT:
         return MetaOf<Vec4u64>();
      case VK_FORMAT_R8G8B8A8_SNORM:
         return MetaOf<Vec4i8>();
      case VK_FORMAT_R16G16B16A16_SNORM:
         return MetaOf<Vec4i16>();
      case VK_FORMAT_R32G32B32A32_SINT:
         return MetaOf<Vec4i32>();
      case VK_FORMAT_R64G64B64A64_SINT:
         return MetaOf<Vec4i64>();
      default:
         break;
   }

   LglsError("Unsupported format");
   return {};
}

/// Converter from PC shader to VK shader stage                               
///   @param stage - the shader stage                                         
///   @return the vulkan equivalent                                           
constexpr VkShaderStageFlagBits AsVkStage(ShaderStage::Enum stage) noexcept {
   constexpr VkShaderStageFlagBits vkstages[ShaderStage::Counter] = {
      VK_SHADER_STAGE_VERTEX_BIT,
      VK_SHADER_STAGE_GEOMETRY_BIT,
      VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
      VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
      VK_SHADER_STAGE_FRAGMENT_BIT,
      VK_SHADER_STAGE_COMPUTE_BIT
   };

   return vkstages[stage];
}

/// Converter from PC primitive to VK primitive                               
///   @param meta - the primitive type                                        
///   @return the vulkan equivalent                                           
inline VkPrimitiveTopology AsVkPrimitive(DMeta meta) {
   if (meta.CastsTo(MetaDataOf<Math::Point>()))
      return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
   if (meta.CastsTo(MetaDataOf<Math::TriangleStrip>()))
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
   if (meta.CastsTo(MetaDataOf<Math::TriangleFan>()))
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
   if (meta.CastsTo(MetaDataOf<Math::Triangle>()))
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
   if (meta.CastsTo(MetaDataOf<Math::LineStrip>()))
      return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
   if (meta.CastsTo(MetaDataOf<Math::Line>()))
      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;

   LglsError("Unsupported topology");
   return VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
}

/// Helper function for converting colors to floats                           
/// If data is made of integers, colors will be normalized in the 255 range   
///   @param color - the color to convert to RGBAf                            
///   @return a floating point RGBA vector                                    
inline RGBAf AnyColorToVector(const Many& color) {
   // LOCAL (not upstream): the member-reflection API used here was removed
   // on wip; the function is unused inside the module, so only convert.
   return color.template As<RGBAf>();
}
