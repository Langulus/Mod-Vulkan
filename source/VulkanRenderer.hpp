///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "VulkanPipeline.hpp"
#include "VulkanLayer.hpp"
#include "inner/VulkanMemory.hpp"
#include "inner/VulkanGeometry.hpp"
#include "inner/VulkanTexture.hpp"
#include "inner/VulkanShader.hpp"
#include "inner/VulkanSwapchain.hpp"
#include <Langulus/Verbs/Create.hpp>
#include <Langulus/Verbs/Interpret.hpp>
#include <Langulus/Math/Gradient.hpp>
#include <Langulus/TPin.hpp>
#include "inner/VulkanClipMask.hpp"
#if LANGULUS(TESTING)
   #include "../test/DrawProbe.hpp"
#endif


///                                                                           
///   Vulkan renderer                                                         
///                                                                           
/// Binds with a window and renders to it. Manages framebuffers, VRAM         
/// contents, and layers                                                      
struct VulkanRenderer : Things::Renderer, ProducedFrom<Vulkan>
#if LANGULUS(TESTING)
   , VulkanDrawProbe
#endif
{
   using CTTI_Abstract  = No;
   using CTTI_Producer  = Vulkan;
   using CTTI_Bases     = Things::Renderer;
   using CTTI_Ability   = Types<Verbs::Create, Verbs::Interpret>;

protected:
   friend struct UBO;
   friend struct SamplerUBO;
   friend struct VulkanPipeline;
   friend struct VulkanShader;
   friend struct VulkanGeometry;
   friend struct VulkanTexture;
   friend struct VulkanCamera;
   friend struct VulkanSwapchain;
   friend struct VulkanLayer;
   friend struct VulkanRenderable;

protected:
   //                                                                   
   // Runtime updatable variables                                       
   //                                                                   
   
   // The platform window, where the renderer is created                
   Ref<const Things::Window> mWindow;
   // The time gradient, used for animations                            
   Ref<TGradient<Time>> mTime;
   // Mouse position, can be passed to shaders                          
   Ref<Grad2v2> mMousePosition;
   // Mouse scroll, can be passed to shaders                            
   Ref<Grad2v2> mMouseScroll;

   // Rendering surface                                                 
   VkOwn<VkSurfaceKHR> mSurface;
   // The logical device                                                
   VkOwn<VkDevice> mDevice;
   // VRAM memory properties                                            
   VulkanMemory mVRAM;
   // Physical device properties                                        
   VkPhysicalDeviceProperties mPhysicalProperties {};
   // Physical device features                                          
   VkPhysicalDeviceFeatures mPhysicalFeatures {};

   // The swapchain interface                                           
   VulkanSwapchain mSwapchain;

   // The main rendering pass                                           
   TMany<VkAttachmentDescription> mPassAttachments;
   VkOwn<VkRenderPass> mPass;
   VulkanClipMask mClipMask;
   VkFormat mDepthStencilFormat {};
#if LANGULUS(TESTING)
   VkQueryPool mCoverageQuery {};
   bool mMeasureNextDraw {};
   bool mMeasured {};
   void MeasureNextDraw() override;
   bool HadVisibleSamples() const override;
#endif

   // Graphics family                                                   
   uint32_t mGraphicIndex {};
   // Presentation family                                               
   uint32_t mPresentIndex {};
   // Transfer family                                                   
   uint32_t mTransferIndex {};
   // The set of families                                               
   QueueFamilies mFamilies;

   // For draw commands                                                 
   VkOwn<VkCommandPool> mCommandPool;

   // For drawing                                                       
   VkOwn<VkQueue> mRenderQueue;
   // For presenting                                                    
   VkOwn<VkQueue> mPresentQueue;

   // Previous resolution (for detecting change)                        
   Pin<Scale2> mResolution;

   // Layers                                                            
   TFactory<VulkanLayer> mLayers;
   // Pipelines                                                         
   TFactoryUnique<VulkanPipeline> mPipelines;
   // Shader library                                                    
   TFactoryUnique<VulkanShader> mShaders;
   // Geometry content mirror, keeps RAM/VRAM synchronized              
   TFactoryUnique<VulkanGeometry> mGeometries;
   // Texture content mirror, keeps RAM/VRAM synchronized               
   TFactoryUnique<VulkanTexture> mTextures;

public:
   VulkanRenderer(Vulkan const*, Neat const&);
   ~VulkanRenderer();

   void Detach();
   void Refresh() override;

   void Create(Verb&);
   void Interpret(Verb&);

   void Draw();

   auto GetVulkanInstance() const noexcept -> VkInstance;
   auto GetAdapter() const noexcept -> VkPhysicalDevice;
   auto GetWindow() const noexcept -> Things::Window const*;
   auto GetOuterUBOAlignment() const noexcept -> size_t;
   auto GetRenderCB() const noexcept -> VkCommandBuffer;
   auto GetResolution() const noexcept -> Scale2 const&;
   auto GetSurface() const noexcept -> VkSurfaceKHR;
};
