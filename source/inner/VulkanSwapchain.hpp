///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "../Export.hpp"


///                                                                           
///   Vulkan swapchain                                                        
///                                                                           
struct VulkanSwapchain {
protected:
   friend struct VulkanRenderer;
   VulkanRenderer& mRenderer;
   Text Self() const;

   // Swap chain                                                        
   VkOwn<VkSwapchainKHR> mSwapChain;

   // Images for the swap chain framebuffers                            
   TMany<VulkanImage> mFrameImages;
   // Swap chain frame views                                            
   FrameViews mFrameViews;
   // Framebuffers                                                      
   FrameBuffers mFrameBuffers;
   // Fence for each framebuffer                                        
   ::std::vector<VkFence> mNewBufferFence;

   // I think this is not used                                          
   VkOwn<VkSemaphore> mNewFrameFence;
   // Frame finished                                                    
   VkOwn<VkSemaphore> mFrameFinished;

   // Current frame index                                               
   uint32_t mCurrentFrame {};

   // Command buffers                                                   
   CmdBuffers mCommandBuffer;
   // Depth image                                                       
   VulkanImage mDepthImage;
   // Depth image view                                                  
   VkOwn<VkImageView> mDepthImageView;

   // Always keep a reference to a screenshot, to avoid reallocation    
   Ref<Things::Image> mScreenshot;

public:
   VulkanSwapchain() = delete;
   VulkanSwapchain(VulkanRenderer&) noexcept;

   void Create(const VkSurfaceFormatKHR&, const QueueFamilies&);
   void Recreate(const QueueFamilies&);
   void Destroy();

   bool StartRendering();
   bool EndRendering();

   [[nodiscard]] VkSurfaceFormatKHR GetSurfaceFormat() const noexcept;
   [[nodiscard]] VkCommandBuffer GetRenderCB() const noexcept;
   [[nodiscard]] VkFramebuffer GetFramebuffer() const noexcept;
   [[nodiscard]] const VulkanImage& GetCurrentImage() const noexcept;
   [[nodiscard]] Ref<Things::Image> TakeScreenshot();
};
