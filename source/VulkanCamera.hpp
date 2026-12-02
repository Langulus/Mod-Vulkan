///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "Export.hpp"
#include <Langulus/CppAPI/Physical.hpp>
#include <Langulus/Math/Range.hpp>
 

///                                                                           
///   Camera unit                                                             
struct VulkanCamera final : Things::Graphics, ProducedFrom<VulkanLayer> {
   using CTTI_Abstract  = No;
   using CTTI_Bases     = Things::Graphics;

protected:
   friend struct VulkanLayer;

   // Whether or not a perspective projection is used                   
   bool mPerspective {true};
   // The projection matrix                                             
   Mat4 mProjection;
   // Clipping range in all directions, including depth                 
   Range4 mViewport {{0, 0, 0.1, 0}, {720, 480, 1000, 0}};
   // Horizontal field of view, in radians                              
   Radians mFOV {90_deg};
   // Aspect ratio (width / height)                                     
   Real mAspectRatio {Real {720} / Real {480}};
   // Human retina is 32 milimeters (10^-3) across, which means that    
   // we can observe stuff slightly smaller than human octave           
   LevelRange mObservableRange {Level::Default, Level::Max};
   // Eye separation. Stereo if more/less than zero                     
   Real mEyeSeparation {};

   TMany<Things::Instance const*> mInstances;
   Mat4 mProjectionInverted;
   VkViewport mVulkanViewport {0, 0, 640, 480, 0, 1};
   VkRect2D mVulkanScissor {{0, 0}, {640, 480}};
   Scale2u32 mResolution {640, 480};

public:
   VulkanCamera(VulkanLayer const*, Neat const&);

   void Refresh();
   void Compile();
   Mat4 GetViewTransform(LOD const&) const;
   Mat4 GetViewTransform(Level const& = {}) const;
};
