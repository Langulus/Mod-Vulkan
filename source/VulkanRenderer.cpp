///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "Vulkan.hpp"
#include <Langulus/CppAPI/Platform.hpp>
#include <set>


/// Descriptor constructor                                                    
///   @param producer the renderer producer                                   
///   @param descriptor the renderer descriptor                               
VulkanRenderer::VulkanRenderer(Vulkan const* producer, Neat const& descriptor)
   : Downcastable {this}
   , ProducedFrom {producer, descriptor}
   , mSwapchain   {*this} {
   VERBOSE_VULKAN("Initializing...");
   // Textures and their pipelines can both exceed the default 32-entry hive page.
   mTextures.Reserve(96);
   mPipelines.Reserve(96);

   // Retrieve relevant tags from the environment                     
   mWindow = SeekPartAux<Things::Window>(descriptor);
   LglsAssert(mWindow,
      "No window available for renderer - did you create a window component "
      "_before_ creating the renderer?"
   );

   if (not SeekValueAux<Tags::Size>(descriptor, mResolution))
      mResolution = mWindow->GetSize();

   SeekValueAux<Tags::Time>(descriptor, mTime);
   SeekValueAux<Tags::MousePosition>(descriptor, mMousePosition);
   SeekValueAux<Tags::MouseScroll>(descriptor, mMouseScroll);

   // Create native surface                                             
   if (not CreateNativeVulkanSurfaceKHR(GetVulkanInstance(), *mWindow, mSurface.Get())) {
      Detach();
      LglsError("Error creating window surface");
   }

   // Check adapter functionality                                       
   const auto adapter = GetAdapter();
   uint32_t queueCount;
   vkGetPhysicalDeviceQueueFamilyProperties(adapter, &queueCount, nullptr);
   if (queueCount == 0) {
      Detach();
      LglsError("No queue families");
   }

   std::vector<VkQueueFamilyProperties> queueProperties(queueCount);
   vkGetPhysicalDeviceQueueFamilyProperties(adapter, &queueCount, &queueProperties[0]);

   // Not all queues support presenting. Find one that does.            
   std::vector<VkBool32> supportsPresent(queueCount);
   for (uint32_t i = 0; i < queueCount; i++) {
      if (vkGetPhysicalDeviceSurfaceSupportKHR(adapter, i, mSurface, &supportsPresent[i])) {
         Detach();
         LglsError("vkGetPhysicalDeviceSurfaceSupportKHR failed");
      }
   }

   mGraphicIndex = UINT32_MAX;
   mPresentIndex = UINT32_MAX;
   mTransferIndex = UINT32_MAX;
   for (uint32_t i = 0; i < queueCount; i++) {
      if ((queueProperties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
         if (queueProperties[i].queueFlags & VK_QUEUE_TRANSFER_BIT and mTransferIndex == UINT32_MAX)
            mTransferIndex = i;
         if (mGraphicIndex == UINT32_MAX)
            mGraphicIndex = i;

         if (supportsPresent[i] == VK_TRUE) {
            mGraphicIndex = i;
            mPresentIndex = i;
            break;
         }
      }
      else if (queueProperties[i].queueFlags & VK_QUEUE_TRANSFER_BIT)
         mTransferIndex = i;
   }

   if (mGraphicIndex == UINT32_MAX or mPresentIndex == UINT32_MAX) {
      Detach();
      LglsError(
         "Your graphical adapter doesn't support rendering or presenting to screen"
      );
   }

   if (mGraphicIndex != mPresentIndex) {
      Logger::Warning(this,
         "Performance warning: graphics and present queues are on separate devices. "
         "This means that one device might need to wait for the other to complete buffer copy operations");
   }

   if (mTransferIndex == UINT32_MAX) {
      Detach();
      LglsError(
         "Your graphical adapter doesn't support memory transfer operations. "
         "Is this even possible? Aborting just in case, because you can't use your VRAM..."
      );
   }
   else if (mTransferIndex == mGraphicIndex or mTransferIndex == mPresentIndex) {
      Logger::Warning(this,
         "Performance warning: you do not have a dedicated memory transfer queue. "
         "This means that VRAM copy operations might wait for other GPU operations to finish first");
   }

   // Create queues for rendering & presenting                          
   std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
   mFamilies <<= mGraphicIndex <<= mPresentIndex <<= mTransferIndex;

   float queuePriority = 1.0f;
   for (auto queueFamily : mFamilies) {
      VkDeviceQueueCreateInfo queueCreateInfo {};
      queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
      queueCreateInfo.queueFamilyIndex = queueFamily;
      queueCreateInfo.queueCount = 1;
      queueCreateInfo.pQueuePriorities = &queuePriority;
      queueCreateInfos.push_back(queueCreateInfo);
   }

   // Create the device with required graphics & presentation           
   std::vector<const char*> extensions;
   extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);

   // Specify required features here                                    
   VkPhysicalDeviceFeatures deviceFeatures {};
   deviceFeatures.fillModeNonSolid = VK_TRUE;

   VkDeviceCreateInfo deviceInfo {};
   deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
   deviceInfo.pQueueCreateInfos = queueCreateInfos.data();
   deviceInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
   deviceInfo.pEnabledFeatures = &deviceFeatures;
   deviceInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
   deviceInfo.ppEnabledExtensionNames = extensions.data();

   #if LANGULUS_DEBUG()
      // Add debug layers                                               
      deviceInfo.enabledLayerCount = 
         static_cast<uint32_t>(Mut(mProducer)->GetValidationLayers().size());
      deviceInfo.ppEnabledLayerNames = 
         Mut(mProducer)->GetValidationLayers().data();
   #endif

   // Create the logical device                                         
   if (vkCreateDevice(adapter, &deviceInfo, nullptr, &mDevice.Get())) {
      Detach();
      LglsError("Could not create logical device for rendering");
   }

   mVRAM.Initialize(adapter, mDevice, mTransferIndex);

   vkGetDeviceQueue(mDevice, mGraphicIndex, 0, &mRenderQueue.Get());
   vkGetDeviceQueue(mDevice, mPresentIndex, 0, &mPresentQueue.Get());

   // Create command pool for rendering                                 
   VkCommandPoolCreateInfo poolInfo {};
   poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
   poolInfo.queueFamilyIndex = mGraphicIndex;
   poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

   if (vkCreateCommandPool(mDevice, &poolInfo, nullptr, &mCommandPool.Get())) {
      Detach();
      LglsError("Can't create command pool for rendering");
   }

   const auto format = mSwapchain.GetSurfaceFormat();

   // Define color attachment for the back buffer                       
   VkAttachmentDescription colorAttachment {};
   colorAttachment.format = format.format;
   colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
   colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
   colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
   colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
   colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
   colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
   colorAttachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
   mPassAttachments << colorAttachment;

   // Define depth attachment for the back buffer                       
   VkAttachmentDescription depthAttachment {};
   for (auto candidate : {VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}) {
      if (mVRAM.CheckFormatSupport(candidate, VK_IMAGE_TILING_OPTIMAL, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) {
         mDepthStencilFormat = candidate;
         break;
      }
   }
   if (!mDepthStencilFormat) {
      Detach();
      LglsError("No supported depth-stencil attachment format");
   }
   depthAttachment.format = mDepthStencilFormat;
   depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
   depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
   depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
   depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
   depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
   depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
   depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
   mPassAttachments << depthAttachment;

   // Subpass description                                               
   VkAttachmentReference colorAttachmentRef {};
   colorAttachmentRef.attachment = 0;
   colorAttachmentRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

   VkAttachmentReference depthAttachmentRef {};
   depthAttachmentRef.attachment = 1;
   depthAttachmentRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

   VkSubpassDescription subpass {};
   subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
   subpass.colorAttachmentCount = 1;
   subpass.pColorAttachments = &colorAttachmentRef;
   subpass.pDepthStencilAttachment = &depthAttachmentRef;

   // Create the main render pass                                       
   VkSubpassDependency dependency {};
   dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
   dependency.dstSubpass = 0;
   dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
      | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
   dependency.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
   dependency.dstStageMask = dependency.srcStageMask;
   dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT
      | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

   VkRenderPassCreateInfo renderPassInfo {};
   renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
   renderPassInfo.attachmentCount = static_cast<uint32_t>(mPassAttachments.GetCount());
   renderPassInfo.pAttachments = mPassAttachments.GetRaw();
   renderPassInfo.subpassCount = 1;
   renderPassInfo.pSubpasses = &subpass;
   renderPassInfo.dependencyCount = 1;
   renderPassInfo.pDependencies = &dependency;

   if (vkCreateRenderPass(mDevice, &renderPassInfo, nullptr, &mPass.Get())) {
      Detach();
      LglsError("Can't create main rendering pass");
   }

   // Create the swap chain                                             
   try { mSwapchain.Create(format, mFamilies); }
   catch (...) {
      Detach();
      throw;
   }

   // Get device properties                                             
   vkGetPhysicalDeviceProperties(adapter, &mPhysicalProperties);

   // Get device features                                               
   vkGetPhysicalDeviceFeatures(adapter, &mPhysicalFeatures);

   Couple(descriptor);
   VERBOSE_VULKAN("Initialized");
}

/// Destroy anything created                                                  
void VulkanRenderer::Detach() {
   if (mDevice) vkDeviceWaitIdle(mDevice);
   // Pipeline descriptors reference their layer, and renderables reference
   // pipelines. Break that cycle while both the layer and device are alive.
   for (auto& layer : mLayers)
      layer.Detach();
   mLayers.Reset();
   mPipelines.Reset();
   mTextures.Reset();
   mGeometries.Reset();
   mShaders.Reset();
   mWindow.Reset();

   if (mDevice) {
      mClipMask.Destroy(mDevice);
#if LANGULUS(TESTING)
      vkDestroyQueryPool(mDevice, mCoverageQuery, nullptr);
      mCoverageQuery = VK_NULL_HANDLE;
#endif
      mSwapchain.Destroy();
      if (mPass)
         vkDestroyRenderPass(mDevice, mPass, nullptr);
      if (mCommandPool)
         vkDestroyCommandPool(mDevice, mCommandPool, nullptr);
      mVRAM.Destroy();
      vkDestroyDevice(mDevice, nullptr);
      mDevice = nullptr;
   }

   if (mSurface) {
      vkDestroySurfaceKHR(GetVulkanInstance(), mSurface, nullptr);
      mSurface = nullptr;
   }

   ProducedFrom<Vulkan>::Teardown();
}

/// Renderer destruction                                                      
VulkanRenderer::~VulkanRenderer() {
   Detach();
}

/// React to changes in environment                                           
void VulkanRenderer::Refresh() {
   // Resize swapchain from the environment                             
   Scale2 const previousResolution = *mResolution;
   if (not SeekValue<Tags::Size>(mResolution))
      mResolution = mWindow->GetSize();

   if (*mResolution != previousResolution) {
      mSwapchain.Recreate(mFamilies);
      vkDeviceWaitIdle(mDevice);
   }

   // Refresh time and mouse properties                                 
   SeekValue<Tags::Time>(mTime);
   SeekValue<Tags::MousePosition>(mMousePosition);
   SeekValue<Tags::MouseScroll>(mMouseScroll);
}

/// Introduce renderables, cameras, lights, shaders, textures, geometry       
/// Also initialized the renderer if a window is provided                     
///   @param verb - creation verb                                             
void VulkanRenderer::Create(Verb& verb) {
   mLayers.Create(this, verb);
   mPipelines.Create(this, verb);
   mShaders.Create(this, verb);
   mGeometries.Create(this, verb);
   mTextures.Create(this, verb);
}

/// Interpret the renderer as an A::Texture, i.e. take a screenshot           
///   @param verb - interpret verb                                            
void VulkanRenderer::Interpret(Verb& verb) {
   verb.ForEach([&](DMeta meta) {
      if (meta.CastsTo(MetaDataOf<Things::Image>()))
         verb << mSwapchain.TakeScreenshot().Get();
   });
}

/// Render an object, along with all of its children                          
/// Rendering pipeline depends on each entity's components                    
void VulkanRenderer::Draw() {
   if (mWindow->IsMinimized())
      return;

   // Wait for previous present to finish                               
   vkQueueWaitIdle(mPresentQueue);

   // Reset all pipelines that already exist                            
   for (auto& pipe : mPipelines)
      pipe.ResetUniforms();

   // Generate the draw lists for all layers                            
   // This will populate uniform buffers for all relevant pipelines     
   PipelineSet relevantPipes;
   for (auto& layer : mLayers)
      layer.Generate(relevantPipes);

   // Upload any uniform buffer changes to VRAM                         
   // Once this data is uploaded, we're free to prepare the next frame  
   for (auto pipe : relevantPipes) {
      // LOCAL (not upstream): these come from the hierarchy (a Temporal 
      // flow, an input gatherer) and may be missing - e.g. no Temporal   
      if (mTime)
         Mut(*pipe)->SetUniform<Rate::Tick, Tags::Time>(
            mTime->Current());
      if (mMousePosition)
         Mut(*pipe)->SetUniform<Rate::Tick, Tags::MousePosition>(
            mMousePosition->Current());
      if (mMouseScroll)
         Mut(*pipe)->SetUniform<Rate::Tick, Tags::MouseScroll>(
            mMouseScroll->Current());
      Mut(*pipe)->UpdateUniformBuffers();
   }

   // The actual drawing starts here                                    
   if (not mSwapchain.StartRendering())
      return;

#if LANGULUS(TESTING)
   if (mMeasureNextDraw)
      vkCmdResetQueryPool(GetRenderCB(), mCoverageQuery, 0, 1);
#endif
   RenderConfig config {
      GetRenderCB(), mPass, mSwapchain.GetFramebuffer()
   };

   config.mColorClear.color = {{1.0f, 0.0f, 0.0f, 1.0f}};
   config.mDepthClear.depthStencil = {1.0f, 0};
   config.mDepthSweep.colorAttachment = VK_ATTACHMENT_UNUSED;
   config.mDepthSweep.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
   config.mDepthSweep.clearValue.depthStencil = config.mDepthClear.depthStencil;
   config.mPassBeginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
   config.mPassBeginInfo.renderPass = config.mPass;
   config.mPassBeginInfo.framebuffer = config.mFrame;
   config.mPassBeginInfo.renderArea.offset = {0, 0};
   config.mPassBeginInfo.renderArea.extent.width = static_cast<uint32_t>((*mResolution)[0]);
   config.mPassBeginInfo.renderArea.extent.height = static_cast<uint32_t>((*mResolution)[1]);
   config.mPassBeginInfo.clearValueCount = 2;
   config.mPassBeginInfo.pClearValues = &config.mColorClear;

   if (mLayers) {
      // Render all layers                                              
      for (auto const& layer : mLayers)
         layer.Render(config);
   }
   else {
      // No layers available, so just clear screen                      
      VkViewport viewport {};
      viewport.width = (*mResolution)[0];
      viewport.height = (*mResolution)[1];

      VkRect2D scissor {};
      scissor.extent.width = static_cast<uint32_t>(viewport.width);
      scissor.extent.height = static_cast<uint32_t>(viewport.height);

      vkCmdBeginRenderPass(config.mCommands, &config.mPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdSetViewport(config.mCommands, 0, 1, &viewport);
      vkCmdSetScissor(config.mCommands, 0, 1, &scissor);
      vkCmdEndRenderPass(config.mCommands);
   }

   // Swap buffers and conclude this frame                              
   mSwapchain.EndRendering();
}

#if LANGULUS(TESTING)
void VulkanRenderer::MeasureNextDraw() {
   if (!mCoverageQuery) {
      VkQueryPoolCreateInfo info {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
      info.queryType = VK_QUERY_TYPE_OCCLUSION;
      info.queryCount = 1;
      LglsAssert(vkCreateQueryPool(mDevice, &info, nullptr, &mCoverageQuery) == VK_SUCCESS,
                 "Cannot create visibility query");
   }
   mMeasured = false;
   mMeasureNextDraw = true;
}

bool VulkanRenderer::HadVisibleSamples() const {
   LglsAssert(mMeasured, "No content draw was recorded");
   uint64_t samples;
   LglsAssert(vkGetQueryPoolResults(mDevice, mCoverageQuery, 0, 1, sizeof(samples), &samples,
      sizeof(samples), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT) == VK_SUCCESS, "Visibility query failed");
   return samples != 0;
}
#endif

/// Get the vulkan library instance                                           
///   @return the instance handle                                             
VkInstance VulkanRenderer::GetVulkanInstance() const noexcept {
   return Mut(mProducer)->mInstance;
}

/// Get the chosen GPU adapter                                                
///   @return the physical device handle                                      
VkPhysicalDevice VulkanRenderer::GetAdapter() const noexcept {
   return Mut(mProducer)->mAdapter;
}

/// Get the window interface                                                  
///   @return the window interface                                            
Things::Window const* VulkanRenderer::GetWindow() const noexcept {
   return *mWindow;
}

/// Get hardware dependent UBO outer alignment for dynamic buffers            
///   @return the alignment                                                   
Offset VulkanRenderer::GetOuterUBOAlignment() const noexcept {
   return static_cast<Offset>(
      mPhysicalProperties.limits.minUniformBufferOffsetAlignment
   );
}

/// Get the command buffer for the current frame                              
///   @return the command buffer                                              
VkCommandBuffer VulkanRenderer::GetRenderCB() const noexcept {
   return mSwapchain.GetRenderCB();
}

/// Get the current resolution                                                
///   @return the resolution                                                  
Scale2 const& VulkanRenderer::GetResolution() const noexcept {
   return *mResolution;
}

/// Get the native surface                                                    
///   @return the surface                                                     
VkSurfaceKHR VulkanRenderer::GetSurface() const noexcept {
   return mSurface;
}