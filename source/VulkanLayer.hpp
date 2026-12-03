///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "VulkanCamera.hpp"
#include "VulkanRenderable.hpp"
#include "VulkanLight.hpp"
#include "VulkanClip.hpp"
#include "inner/VulkanMemory.hpp"
#include <Langulus/TSet.hpp>

LANGULUS_DEFINE_TAG(Hidden, "Exclude this Thing and its descendants from drawing");

struct LayerSubscriber {
   const VulkanPipeline* pipeline {};
   PipeSubscriber sub {};
};

struct RenderConfig {
   // Command buffer to render to                                       
   VkCommandBuffer mCommands;
   // Render pass to render to                                          
   const VkRenderPass& mPass;
   // Framebuffer to render to                                          
   const VkFramebuffer& mFrame;
   // Color clear values                                                
   VkClearValue mColorClear {};
   // Depth clear values                                                
   VkClearValue mDepthClear {};
   // Depth sweep                                                       
   VkClearAttachment mDepthSweep {};
   // Pass begin info                                                   
   mutable VkRenderPassBeginInfo mPassBeginInfo {};
};

using LevelSet = TSetSorted<Level>;
using CameraSet = TSetUnsorted<const VulkanCamera*>;
using PipelineSet = TSetUnsorted<VulkanPipeline*>;


///                                                                           
///   Graphics layer unit                                                     
///                                                                           
/// A logical group of cameras, renderables, and lights, isolated from other  
/// layers. Useful for capsulating a GUI, for example.                        
struct VulkanLayer : Things::Layer, ProducedFrom<VulkanRenderer> {
   using CTTI_Abstract  = No;
   using CTTI_Producer  = VulkanRenderer;
   using CTTI_Bases     = Things::Layer;
   using CTTI_Ability   = Verbs::Create;

protected:
   friend struct VulkanCamera;
   friend struct VulkanRenderable;
   friend struct VulkanLight;
   friend struct VulkanPipeline;

   // List of cameras                                                   
   TFactory<VulkanCamera> mCameras;
   // List of rendererables                                             
   TFactory<VulkanRenderable> mRenderables;
   Vec2 mLogicalSize {};
   // LOCAL (not upstream): every renderable of this layer, in creation  
   // order. Iterating the factory's THive (blocks of 32) skipped the     
   // renderables past the first block - they were created, but never drawn
   std::vector<VulkanRenderable const*> mAllRenderables;
   // List of lights                                                    
   TFactory<VulkanLight> mLights;
   TFactory<VulkanClip> mClips;
   // A cache of relevant pipelines                                     
   PipelineSet mRelevantPipelines;
   // A cache of relevant levels                                        
   LevelSet mRelevantLevels;
   // A cache of relevant cameras                                       
   CameraSet mRelevantCameras;

   // Subscribers, used only for hierarchical styled layers             
   // Otherwise, VulkanPipeline::Subscriber is used                     
   TMany<LayerSubscriber> mSubscribers;
   TMany<Count> mSubscriberCountPerLevel;
   TMany<Count> mSubscriberCountPerCamera;

   /// The layer style determines how the scene will be compiled              
   /// Combine these flags to configure the layer to your needs               
   enum Style {
      /// Batched layers are compiled for optimal performance, by grouping    
      /// all similar renderables and drawing them at once This is the        
      /// opposite of hierarchical rendering, because it destroys the order   
      /// in which renderables appear. It is best suited for non-blended,     
      /// depth-tested scenes                                                 
      Batched = 0,

      /// Hierarchical layers preserve the order in which elements occur      
      /// It is the opposite of batched rendering, because structure is       
      /// preserved. This style is a bit less efficient, but is mandatory for 
      /// rendering UI, for example                                           
      Hierarchical = 1,

      /// A multilevel layer supports instances that are not in the default   
      /// human level. It is useful for rendering objects of the size of      
      /// the universe, or of the size of atoms, depending on the camera      
      /// configuration. Works by rendering the biggest levels first,         
      /// working down to the camera's level range, clearing the depth        
      /// after each successive level. This way one can seamlessly            
      /// compose infinitely complex scenes. Needless to say, this incurs     
      /// some performance penalty, despite being as optimized as possible.   
      Multilevel = 2,

      /// If enabled, will separate light computation on a different pass     
      /// Significantly improves performance on scenes with complex           
      /// lighting and shadowing, but does incur some memory costs.           
      DeferredLights = 4,

      /// If enabled will sort instances by distance to camera (depth),       
      /// before committing them for rendering                                
      Sorted = 8,

      /// The default visual layer style                                      
      Default = Batched | Multilevel | DeferredLights
   };

   Style mStyle = Style::Default;

public:
   VulkanLayer(VulkanRenderer const*, Neat const&);
   ~VulkanLayer();

   void Create(Verb&);
   bool Generate(PipelineSet&);
   void Render(RenderConfig const&) const;
   void Detach();

   auto GetStyle() const noexcept -> Style;
   auto GetWindow() const noexcept -> Things::Window const*;

private:
   void CompileCameras();

   size_t CompileLevelBatched(Mat4 const&, Mat4 const&, Level, PipelineSet&);
   size_t CompileLevelHierarchical(Mat4 const&, Mat4 const&, Level, PipelineSet&);
   size_t CompileThing(Things::Thing const*, LOD&, Mat4 const&, PipelineSet&);
   auto   CompileInstance(VulkanRenderable const*, Things::Instance const*, LOD&,
                          Things::Thing const*, Mat4 const&) -> VulkanPipeline*;
   size_t CompileLevels();

   void RenderBatched(RenderConfig const&) const;
   void RenderHierarchical(RenderConfig const&) const;
};
