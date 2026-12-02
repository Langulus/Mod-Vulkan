///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "Vulkan.hpp"


/// Descriptor constructor                                                    
///   @param producer the camera producer                                     
///   @param descriptor the camera descriptor                                 
VulkanCamera::VulkanCamera(VulkanLayer const* producer, Neat const& descriptor)
   : Downcastable {this} 
   , ProducedFrom {producer, descriptor} {
   VERBOSE_VULKAN("Initializing...");
   Couple(descriptor);
   VERBOSE_VULKAN("Initialized");
}

/// Compile the camera                                                        
void VulkanCamera::Compile() {
   mResolution = Mut(Mut(mProducer)->mProducer)->mWindow->GetSize();

   if (mResolution[0] <= 1)
      mResolution[0] = 1;
   if (mResolution[1] <= 1)
      mResolution[1] = 1;

   mAspectRatio = static_cast<Real>(mResolution[0])
                / static_cast<Real>(mResolution[1]);
   mViewport.mMax.xy() = mResolution;

   if (mPerspective) {
      // Perspective is enabled, so use FOV, aspect ratio, and viewport 
      // Also, Vulkan uses a flipped coordinate system                  
      // The final projection coordinates should look like that:        
      //                                                                
      //                  +Aspect*Y                                     
      //                      ^    ^ looking at +Z (towards the screen) 
      //                      |   /                                     
      //               -X+Y   |  /      +X+Y                            
      //                      | /                                       
      //                      |/                                        
      //   -1X <--------------+--------------> +1X                      
      //                screen center                                   
      //                      |                                         
      //               -X-Y   |         +X-Y                            
      //                      v                                         
      //                  -Aspect*Y                                     
      //                                                                
      constexpr auto vulkanAdapter = Mat4::Scale(Vec3 {1, -1, -1});
      mProjection = vulkanAdapter * Matrix::PerspectiveFOV(
         mFOV, mAspectRatio, mViewport.mMin[2], mViewport.mMax[2]
      );
   }
   else {
      // Orthographic is enabled, so use only viewport                  
      // Origin shall be at the top-left, x/y increasing bottom-right   
      // The final projection coordinates should look like that:        
      //                                                                
      //   top-left screen corner                                       
      //     +--------------> +X                                        
      //     |                      looking at +Z (towards the screen)  
      //     |         +X+Y                                             
      //     v                                                          
      //   +Aspect*Y                                                    
      //                                                                
      mProjection = Matrix::Orthographic(
         mViewport.mMax[0], mViewport.mMax[1], 
         mViewport.mMin[2], mViewport.mMax[2]
      );
   }

   mProjectionInverted = mProjection.Invert();

   const auto viewport = mViewport.Length();
   const auto offset = mViewport.mMin;
   mVulkanViewport.width = viewport[0];
   mVulkanViewport.height = viewport[1];
   mVulkanViewport.x = offset[0];
   mVulkanViewport.y = offset[1];
   // LOCAL (not upstream): without it maxDepth is 0 (see VulkanLayer.cpp)
   mVulkanViewport.minDepth = 0.0f;
   mVulkanViewport.maxDepth = 1.0f;
   mVulkanScissor.extent.height = uint32_t(viewport[1]);
   mVulkanScissor.extent.width = uint32_t(viewport[0]);
   mVulkanScissor.offset.x = int32_t(offset[0]);
   mVulkanScissor.offset.y = int32_t(offset[1]);
}

/// Recompile the camera                                                      
void VulkanCamera::Refresh() {
   mInstances.Clear();
   // LOCAL (not upstream): GatherParts<T>() converts Part* to T* through a
   // pointer morphism that is a TODO on wip (asserts), so gather by type and
   // cast each part.
   for (auto part : GatherParts<Seek::Here>(MetaDataOf<Things::Instance>())) {
      if (auto instance = dynamic_cast<const Things::Instance*>(*part))
         mInstances << instance;
   }
}

/// Get view transformation for a given LOD state                             
///   @param lod the level-of-detail state                                    
///   @return the view transformation for the camera                          
Mat4 VulkanCamera::GetViewTransform(LOD const& lod) const {
   if (not mInstances)
      return {};

   return mInstances[0]->GetViewTransform(lod);
}

/// Get view transformation for a given level                                 
///   @param level the level                                                  
///   @return the view transformation for the camera                          
Mat4 VulkanCamera::GetViewTransform(Level const& level) const {
   if (not mInstances)
      return {};

   return mInstances[0]->GetViewTransform(level);
}
