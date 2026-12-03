///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "VulkanRenderer.hpp"


///                                                                           
///   Vulkan graphics module                                                  
///                                                                           
/// Manages and produces renderers. By default, the module itself can convey  
/// GPU computations, if your hardware has the required capabilities          
struct Vulkan final : Things::GraphicsModule {
   using CTTI_Abstract  = No;
   using CTTI_Bases     = Things::GraphicsModule;
   using CTTI_Ability   = Verbs::Create;

protected:
   friend struct VulkanRenderer;

   // The vulkan instance                                               
   VkOwn<VkInstance> mInstance;
   // The physical device                                               
   VkOwn<VkPhysicalDevice> mAdapter;
   // The logical device                                                
   VkOwn<VkDevice> mDevice;
   // The computation queue, should work without renderers              
   VkOwn<VkQueue> mComputer;
   // True if hardware has GPU compute                                  
   bool mSupportsComputation {};
   // True if hardware has dedicated transfer queue                     
   bool mSupportsTransfer {};
   // True if hardware has sparse binding support                       
   bool mSupportsSparseBinding {};
   // List of renderer components                                       
   TFactory<VulkanRenderer> mRenderers;

   #if LANGULUS(DEBUG)
      // Set of validation layers                                       
      TokenSet mValidationLayers;
      // Relays debug messages                                          
      VkDebugReportCallbackEXT mLogRelay;
   #endif

public:
   Vulkan(Runtime*, Neat const&);
   ~Vulkan();

   bool Update(Time) override;
   void Create(Verb&);
   void Teardown() override;

   auto RateDevice(VkPhysicalDevice const&) const -> unsigned;
   auto PickAdapter() const -> VkPhysicalDevice;

   #if LANGULUS(DEBUG)
      auto GetValidationLayers() const noexcept -> TokenSet const&;
      void CheckValidationLayerSupport(TokenSet const&) const;
   #endif
};
