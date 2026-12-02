///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "../Export.hpp"
#include <Langulus/CppAPI/Image.hpp>


///                                                                           
///   VRAM                                                                    
///                                                                           
class VRAM {
protected:
   friend struct VulkanMemory;

   // Memory associated with buffer                                     
   VkOwn<VkDeviceMemory> mMemory;
   // Device associated with the buffer                                 
   VkOwn<VkDevice> mDevice;

public:
   [[nodiscard]] bool IsValid() const noexcept;
   void Reset() noexcept;
   bool Upload(Offset, Size, const void*) const;
   Byte* Lock(Offset, Size) const;
   void Unlock() const;

   [[nodiscard]] auto& GetDevice() const noexcept { return mDevice; }
   [[nodiscard]] auto& GetMemory() const noexcept { return mMemory; }
};


///                                                                           
///   VRAM buffer                                                             
///                                                                           
class VulkanBuffer : public VRAM {
protected:
   friend struct VulkanMemory;

   // Meta                                                              
   DMeta mMeta {};
   // Buffer                                                            
   VkOwn<VkBuffer> mBuffer;

public:
   [[nodiscard]] bool IsValid() const noexcept;
   void Reset() noexcept;
   [[nodiscard]] DMeta GetMeta() const noexcept;
   [[nodiscard]] const VkBuffer& GetBuffer() const noexcept;
};


///                                                                           
///   VRAM image                                                              
///                                                                           
class VulkanImage : public VRAM {
protected:
   friend struct VulkanMemory;

   // Meta                                                              
   ImageView mView;
   // Buffer                                                            
   VkOwn<VkImage> mBuffer;
   // VRAM image info                                                   
   VkImageCreateInfo mInfo {};

public:
   static VulkanImage FromSwapchain(const VkDevice&, const VkImage&, ImageView const&) noexcept;

   [[nodiscard]] bool IsValid() const noexcept;
   void Reset() noexcept;
   [[nodiscard]] ImageView const& GetView() const noexcept;
   [[nodiscard]] VkImage GetImage() const noexcept;
   [[nodiscard]] const VkImageCreateInfo& GetImageCreateInfo() const noexcept;
};

#include "VulkanBuffer.inl"