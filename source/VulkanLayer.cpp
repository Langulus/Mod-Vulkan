///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "Vulkan.hpp"
#include <Langulus/CppAPI/Platform.hpp>
#include <Langulus/CppAPI/Physical.hpp>


/// Descriptor constructor                                                    
///   @param producer the camera producer                                     
///   @param descriptor the camera descriptor                                 
/// LOCAL (not upstream): sets on wip have no last(); levels are few.
static Level LastLevel(LevelSet const& set) {
   Level last {};
   for (auto const& level : set)
      last = level;
   return last;
}

/// LOCAL (not upstream): projection for the camera-less fallback. Without a
/// camera wip used identity matrices, so the frustum was the [-1,1] clip cube
/// and anything placed in pixels (like the test scenes) was culled. Map window
/// pixels instead: (0,0) top-left, x right, y down (Vulkan NDC is y-down),
/// z in [-1000, 1000] -> depth [0, 1].
static Mat4 ScreenSpaceProjection(Scale2 const& size, Vec2 const& logical) {
   const Real w = size[0] > 1 ? Real(size[0]) : Real {1};
   const Real h = size[1] > 1 ? Real(size[1]) : Real {1};
   const auto extent = logical[0] > 0 ? logical : Vec2{w, h};
   const auto scale = std::min(w / extent[0], h / extent[1]);
   auto m = Mat4::Null();
   m.mArray[ 0] = Real {2} * scale / w;
   m.mArray[ 5] = Real {2} * scale / h;
   m.mArray[10] = Real {1} / Real {2000};
   m.mArray[12] = -extent[0] * scale / w;
   m.mArray[13] = -extent[1] * scale / h;
   m.mArray[14] = Real {0.5};
   m.mArray[15] = Real {1};
   return m;
}

VulkanLayer::VulkanLayer(VulkanRenderer const* producer, Neat const& descriptor)
   : Downcastable {this} 
   , ProducedFrom {producer, descriptor} {
   VERBOSE_VULKAN("Initializing...");
   if (auto size = descriptor.GetTag<Tags::Size>()) {
      LglsAssert(size->GetCount() == 2 and (size->Is<Real>() or size->Is<int>()),
                 "A logical layer size needs a width and height");
      for (size_t i = 0; i != 2; ++i) {
         mLogicalSize[i] = size->Is<int>() ? Real(size->AsAt<int>(i)) : size->AsAt<Real>(i);
         LglsAssert(std::isfinite(mLogicalSize[i]) and mLogicalSize[i] > 0, "Invalid logical layer size");
      }
   }
   // Avoid the hive's chained-page teardown issue for typical 2D layers.
   mRenderables.Reserve(96);
   Couple(descriptor);
   VERBOSE_VULKAN("Initialized");
}

VulkanLayer::~VulkanLayer() {
   Detach();
}

void VulkanLayer::Detach() {
   mSubscribers.Reset();
   mRelevantCameras.Reset();
   mRelevantLevels.Reset();
   mRelevantPipelines.Reset();

   for (auto& renderable : mRenderables)
      renderable.Detach();
   mCameras.Reset();
   mRenderables.Reset();
   mLights.Reset();
   mClips.Reset();

   ProducedFrom<VulkanRenderer>::Teardown();
}

/// Create/destroy renderables, cameras, lights                               
///   @param verb creation verb                                               
void VulkanLayer::Create(Verb& verb) {
   mCameras.Create(this, verb);
   mRenderables.Create(this, verb);
   mLights.Create(this, verb);
   mClips.Create(this, verb);
}

/// Generate the draw list for the layer                                      
///   @param pipelines [out] a set of all used pipelines                      
///   @return true if anything renderable was generated                       
bool VulkanLayer::Generate(PipelineSet& pipelines) {
   CompileCameras();
   CompileLevels();
   bool added = false;
   for (auto pipeline : mRelevantPipelines) {
      pipelines <<= Mut(*pipeline);
      added = true;
   }
   return added;
}

/// Compile the camera transformations                                        
void VulkanLayer::CompileCameras() {
   for (auto& camera : mCameras)
      camera.Compile();
}

/// Compile a single renderable instance, culling it if able.                 
/// This will create or reuse a pipeline, capable of rendering it.            
///   @param renderable the renderable to compile                             
///   @param instance the instance to compile                                 
///   @param lod the lod state to use                                         
///   @return the pipeline if instance is relevant                            
VulkanPipeline* VulkanLayer::CompileInstance(
   VulkanRenderable const* renderable,
   Things::Instance const* instance, LOD& lod, Things::Thing const* owner, Mat4 const& viewProjection
) {
   for (auto node = owner; node; node = *node->GetOwner())
      if (node->GetLocalTag(MetaTagOf<Tags::Hidden>())) return nullptr;
   if (not instance) {
      // No instances, so culling based only on default level           
      if (lod.mLevel != Level::Default)
         return nullptr;
      lod.Transform();
   }
   else {
      // Instance available, so cull                                    
      if (instance->Cull(lod))
         return nullptr;
      lod.Transform(instance->GetModelTransform(lod));
   }

   // Get relevant pipeline                                             
   auto pipeline = renderable->GetOrCreatePipeline(lod, this);
   if (not pipeline)
      return nullptr;

   // Get relevant geometry                                             
   const auto geometry = renderable->GetGeometry(lod);
   if (geometry) {
      pipeline->template
         SetUniform<Rate::Renderable, Tags::Mesh>(geometry);
   }

   // Get relevant textures                                             
   const auto textures = renderable->GetTexture(lod);
   if (textures) {
      pipeline->template
         SetUniform<Rate::Renderable, Tags::Image>(textures);
   }

   // Push uniforms                                                     
   pipeline->SetModelAndClips(lod, owner, viewProjection);

   // LOCAL (not upstream): the built-in 2D shaders draw with the       
   // instance color (normalized), white if there's no instance         
   Vec4f color {1, 1, 1, 1};
   if (instance) {
      const auto c = instance->GetColor();
      color = Vec4f {
         static_cast<float>(c.r) / 255.f, static_cast<float>(c.g) / 255.f,
         static_cast<float>(c.b) / 255.f, static_cast<float>(c.a) / 255.f
      };
   }
   pipeline->template
      SetUniform<Rate::Instance, Tags::Color>(color);
   return pipeline;
}

// A shared renderable can have different instances and clip ancestors on
// each owner. Keep the owner with the draw even when batching by pipeline.
static void ForInstances(Things::Thing const* owner, auto&& submit) {
   bool found = false;
   if (owner) {
      for (auto part : owner->GetParts()) {
         if (auto instance = dynamic_cast<const Things::Instance*>(part)) {
            submit(instance);
            found = true;
         }
      }
   }
   if (!found) submit(nullptr);
}

/// Compile an entity and all of its children entities                        
/// Used only for hierarchical styled layers                                  
///   @param thing entity to compile                                          
///   @param lod the lod state to use                                         
///   @param pipesPerCamera [out] pipelines used by the hierarchy             
///   @return 1 if something from the hierarchy was rendered                  
Count VulkanLayer::CompileThing(Things::Thing const* thing, LOD& lod, Mat4 const& vp, PipelineSet& pipesPerCamera) {
   // Iterate all renderables of the entity, which are part of this     
   // layer - disregard all others                                      
   // LOCAL (not upstream): GatherParts<T>() converts Part* to T* through a
   // pointer morphism that is a TODO on wip (asserts), so gather by type and
   // cast each part.
   TMany<const VulkanRenderable*> relevantRenderables;
   for (auto part : thing->GatherParts<Seek::Here>(MetaDataOf<VulkanRenderable>())) {
      if (auto renderable = dynamic_cast<const VulkanRenderable*>(*part); renderable and renderable->GetProducer() == this)
         relevantRenderables << renderable;
   }

   // Compile the instances associated with these renderables           
   Count renderedInstances = 0;
   for (auto renderable : relevantRenderables) {
      ForInstances(thing, [&](Things::Instance const* instance) {
         auto pipeline = CompileInstance(*renderable, instance, lod, thing, vp);
         if (pipeline) {
            const auto sub = pipeline->PushUniforms<Rate::Instance, false>();
            pipeline->PushUniforms<Rate::Renderable, false>();
            pipesPerCamera <<= pipeline;
            mRelevantPipelines <<= pipeline;

            auto& s = mSubscribers[Index::Last];
            s.pipeline = pipeline;
            s.sub = sub;
            mSubscribers.InsertDefault();

            ++mSubscriberCountPerLevel[Index::Last];
            ++mSubscriberCountPerCamera[Index::Last];
            ++renderedInstances;
         }
      });
   }

   // Nest to children                                                  
   for (auto child : thing->GetChildren())
      renderedInstances += CompileThing(child, lod, vp, pipesPerCamera);

   return renderedInstances > 0;
}

/// Compile a single level's instances hierarchical style                     
///   @param view the camera view matrix                                      
///   @param projection the camera projection matrix                          
///   @param level the level to compile                                       
///   @param pipesPerCamera [out] pipeline set for the current level only     
///   @return the number of compiled entities                                 
Count VulkanLayer::CompileLevelHierarchical(
   Mat4 const& view, Mat4 const& projection, 
   Level level, PipelineSet& pipesPerCamera
) {
   // Recipe view and frustum for culling                            
   LOD lod {level, view, projection};

   // Nest-iterate all children of the layer owner                      
   Count renderedEntities {};
   for (auto const& owner : GetOwners())
      renderedEntities += CompileThing(owner, lod, projection * lod.mViewInverted, pipesPerCamera);
   
   if (renderedEntities) {
      for (auto pipeline : pipesPerCamera) {
         // Push PerLevel uniforms                                      
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::View>(lod.mView);
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::Projection>(projection);
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::Level>(level);
         Mut(*pipeline)->PushUniforms<Rate::Level, false>();
      }

      mSubscriberCountPerLevel.InsertDefault();

      // Store the negative level in the set, so they're always in      
      // a descending order                                             
      mRelevantLevels <<= -level;
   }

   return renderedEntities;
}

/// Compile a single level's instances batched style                          
///   @param view the camera view matrix                                      
///   @param projection the camera projection matrix                          
///   @param level the level to compile                                       
///   @param pipesPerCamera [out] pipeline set for the current level only     
///   @return 1 if anything was rendered, zero otherwise                      
Count VulkanLayer::CompileLevelBatched(
   Mat4 const& view, Mat4 const& projection, 
   Level level, PipelineSet& pipesPerCamera
) {
   // Recipe view and frustum   for culling                          
   LOD lod {level, view, projection};

   // Iterate all renderables                                           
   Count renderedInstances = 0;
   // LOCAL (not upstream): not the THive itself, see mAllRenderables
   const auto vp = projection * lod.mViewInverted;
   for (auto renderablePtr : mAllRenderables) {
      auto const& renderable = *renderablePtr;
      const auto compileOwner = [&](Things::Thing const* owner) {
         ForInstances(owner, [&](Things::Instance const* instance) {
            if (auto pipeline = CompileInstance(&renderable, instance, lod, owner, vp)) {
               pipeline->PushUniforms<Rate::Instance>();
               pipeline->PushUniforms<Rate::Renderable>();
               pipesPerCamera <<= pipeline;
               mRelevantPipelines <<= pipeline;
               ++renderedInstances;
            }
         });
      };
      if (!renderable.GetOwners()) compileOwner(nullptr);
      else for (auto owner : renderable.GetOwners()) compileOwner(owner);
   }

   if (renderedInstances) {
      for (auto pipeline : pipesPerCamera) {
         // Push PerLevel uniforms if required                          
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::View>(lod.mView);
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::Projection>(projection);
         Mut(*pipeline)->SetUniform<Rate::Level, Tags::Level>(level);
         Mut(*pipeline)->PushUniforms<Rate::Level>();

         // Store the negative level in the set, so they're always in   
         // a descending order                                          
         mRelevantLevels <<= -level;
      }

      return 1;
   }

   return 0;
}

/// Compile all levels and their instances                                    
///   @return the number of relevant cameras                                  
Count VulkanLayer::CompileLevels() {
   Count renderedCameras = 0;
   mRelevantLevels.Clear();
   mRelevantPipelines.Clear();

   if (mStyle & Style::Hierarchical) {
      mSubscribers.Clear();
      mSubscribers.InsertDefault(1);
      mSubscriberCountPerLevel.Clear();
      mSubscriberCountPerLevel.InsertDefault(1);
      mSubscriberCountPerCamera.Clear();
      mSubscriberCountPerCamera.InsertDefault(1);
   }

   if (not mCameras) {
      // No camera, so just render default level on the whole screen    
      PipelineSet pipesPerCamera;
      const auto screen = ScreenSpaceProjection(GetWindow()->GetSize(), mLogicalSize);
      if (mStyle & Style::Hierarchical)
         CompileLevelHierarchical({}, screen, {}, pipesPerCamera);
      else
         CompileLevelBatched({}, screen, {}, pipesPerCamera);

      if (pipesPerCamera) {
         for (auto pipeline : pipesPerCamera) {
            // Push PerCamera uniforms if required                      
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::Projection>(screen);
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::FOV>(Radians {});
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::Size>(GetWindow()->GetSize());
            if (mStyle & Style::Hierarchical)
               Mut(*pipeline)->PushUniforms<Rate::Camera, false>();
            else
               Mut(*pipeline)->PushUniforms<Rate::Camera>();
         }

         if (mStyle & Style::Hierarchical)
            mSubscriberCountPerCamera.InsertDefault(1);
         ++renderedCameras;
      }
   }
   else for (auto const& camera : mCameras) {
      // Iterate all levels per camera                                  
      PipelineSet pipesPerCamera;
      if (mStyle & Style::Multilevel) {
         // Multilevel style - tests all camera-visible levels          
         for (auto level = camera.mObservableRange.mMax; level >= camera.mObservableRange.mMin; --level) {
            const auto view = camera.GetViewTransform(level);
            if (mStyle & Style::Hierarchical)
               CompileLevelHierarchical(view, camera.mProjection, level, pipesPerCamera);
            else
               CompileLevelBatched(view, camera.mProjection, level, pipesPerCamera);
         }
      }
      else if (camera.mObservableRange.Contains(Level::Default)) {
         // Default level style - checks only if camera sees default    
         const auto view = camera.GetViewTransform();
         if (mStyle & Style::Hierarchical)
            CompileLevelHierarchical(view, camera.mProjection, {}, pipesPerCamera);
         else
            CompileLevelBatched(view, camera.mProjection, {}, pipesPerCamera);
      }
      else continue;

      if (pipesPerCamera) {
         for (auto pipeline : pipesPerCamera) {
            // Push PerCamera uniforms if required                      
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::Projection>(camera.mProjection);
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::FOV>(camera.mFOV);
            Mut(*pipeline)->SetUniform<Rate::Camera, Tags::Size>(camera.mResolution);
            if (mStyle & Style::Hierarchical)
               Mut(*pipeline)->PushUniforms<Rate::Camera, false>();
            else
               Mut(*pipeline)->PushUniforms<Rate::Camera>();
         }

         if (mStyle & Style::Hierarchical)
            mSubscriberCountPerCamera.InsertDefault(1);
         mRelevantCameras <<= &camera;
         ++renderedCameras;
      }
   }

   return renderedCameras;
}

/// Render the layer to a specific command buffer and framebuffer             
///   @param config where to render to                                        
void VulkanLayer::Render(RenderConfig const& config) const {
   if (mStyle & Style::Hierarchical)
      RenderHierarchical(config);
   else
      RenderBatched(config);
}

/// Render the layer to a specific command buffer and framebuffer             
/// This is used only for Batched style layers, and relies on previously      
/// compiled set of pipelines                                                 
///   @param config where to render to                                        
void VulkanLayer::RenderBatched(RenderConfig const& config) const {
   // Iterate all valid cameras                                         
   TMapUnsorted<const VulkanPipeline*, Count> done;

   if (not mRelevantCameras) {
      // Rendering using a fallback camera                              
      VkViewport viewport {};
      // LOCAL (not upstream): maxDepth stayed 0, so every fragment got   
      // depth 0 and the depth test let whatever was drawn first win      
      viewport.maxDepth = 1.0f;
      viewport.width = (*Mut(GetProducer())->mResolution)[0];
      viewport.height = (*Mut(GetProducer())->mResolution)[1];

      VkRect2D scissor {};
      scissor.extent.width = static_cast<uint32_t>(viewport.width);
      scissor.extent.height = static_cast<uint32_t>(viewport.height);

      vkCmdBeginRenderPass(config.mCommands, &config.mPassBeginInfo,
         VK_SUBPASS_CONTENTS_INLINE);
      vkCmdSetViewport(config.mCommands, 0, 1, &viewport);
      vkCmdSetScissor(config.mCommands, 0, 1, &scissor);

      // Iterate all relevant levels                                    
      for (auto const& level : mRelevantLevels) {
         // Draw all subscribers to the pipeline for the current level  
         for (auto pipeline : mRelevantPipelines)
            done[pipeline] = pipeline->RenderLevel(done[pipeline], scissor);

         if (level != LastLevel(mRelevantLevels)) {
            // Clear depth after rendering this level (if not last)     
            const VkClearRect rect {scissor, 0, 1};
            vkCmdClearAttachments(config.mCommands, 1, &config.mDepthSweep, 1, &rect);
         }
      }

      // Main pass ends                                                 
      vkCmdEndRenderPass(config.mCommands);
   }
   else for (auto const& camera : mRelevantCameras) {
      // Rendering from each custom camera's point of view              
      config.mPassBeginInfo.renderArea.extent.width = camera->mResolution[0];
      config.mPassBeginInfo.renderArea.extent.height = camera->mResolution[1];

      vkCmdBeginRenderPass(config.mCommands, &config.mPassBeginInfo,
         VK_SUBPASS_CONTENTS_INLINE);
      vkCmdSetViewport(config.mCommands, 0, 1, &camera->mVulkanViewport);
      vkCmdSetScissor(config.mCommands, 0, 1, &camera->mVulkanScissor);

      // Iterate all relevant levels                                    
      for (auto const& level : mRelevantLevels) {
         // Draw all subscribers to the pipeline for the current level  
         for (auto pipeline : mRelevantPipelines)
            done[pipeline] = pipeline->RenderLevel(done[pipeline], camera->mVulkanScissor);

         if (level != LastLevel(mRelevantLevels)) {
            // Clear depth after rendering this level (if not last)     
            const VkClearRect rect {camera->mVulkanScissor, 0, 1};
            vkCmdClearAttachments(config.mCommands, 1, &config.mDepthSweep, 1, &rect);
         }
      }

      // Main pass ends                                                 
      vkCmdEndRenderPass(config.mCommands);
   }
}

/// Render the layer to a specific command buffer and framebuffer             
/// This is used only for Hierarchical style layers, and relies on locally    
/// compiled subscribers, rendering them in their respective order            
///   @param config where to render to                                        
void VulkanLayer::RenderHierarchical(RenderConfig const& config) const {
   Count subscribersDone = 0;
   auto subscriberCountPerLevel = &mSubscriberCountPerLevel[0];

   // Iterate all valid cameras                                         
   if (not mRelevantCameras) {
      VkViewport viewport {};
      // LOCAL (not upstream): maxDepth stayed 0, so every fragment got   
      // depth 0 and the depth test let whatever was drawn first win      
      viewport.maxDepth = 1.0f;
      viewport.width  = (*Mut(GetProducer())->mResolution)[0];
      viewport.height = (*Mut(GetProducer())->mResolution)[1];

      VkRect2D scissor {};
      scissor.extent.width = static_cast<uint32_t>(viewport.width);
      scissor.extent.height = static_cast<uint32_t>(viewport.height);

      vkCmdBeginRenderPass(config.mCommands, &config.mPassBeginInfo,
         VK_SUBPASS_CONTENTS_INLINE);
      vkCmdSetViewport(config.mCommands, 0, 1, &viewport);
      vkCmdSetScissor (config.mCommands, 0, 1, &scissor);

      // Iterate all relevant levels                                    
      for (auto const& level : mRelevantLevels) {
         // Draw all subscribers to the pipeline for the current level  
         for (Count s = 0; s < *subscriberCountPerLevel; ++s) {
            auto& subscriber = mSubscribers[subscribersDone + s];
            subscriber.pipeline->RenderSubscriber(subscriber.sub, scissor);
         }

         if (level != LastLevel(mRelevantLevels)) {
            // Clear depth after rendering this level (if not last)     
            const VkClearRect rect {scissor, 0, 1};
            vkCmdClearAttachments(config.mCommands, 1, &config.mDepthSweep, 1, &rect);
         }

         subscribersDone += *subscriberCountPerLevel;
         ++subscriberCountPerLevel;
      }

      // Main pass ends                                                 
      vkCmdEndRenderPass(config.mCommands);
   }
   else for (auto const& camera : mRelevantCameras) {
      config.mPassBeginInfo.renderArea.extent.width = camera->mResolution[0];
      config.mPassBeginInfo.renderArea.extent.height = camera->mResolution[1];

      vkCmdBeginRenderPass(config.mCommands, &config.mPassBeginInfo,
         VK_SUBPASS_CONTENTS_INLINE);
      vkCmdSetViewport(config.mCommands, 0, 1, &camera->mVulkanViewport);
      vkCmdSetScissor (config.mCommands, 0, 1, &camera->mVulkanScissor);

      // Iterate all relevant levels                                    
      for (auto const& level : mRelevantLevels) {
         // Draw all subscribers to the pipeline for the current level  
         // and camera                                                  
         for (Count s = 0; s < *subscriberCountPerLevel; ++s) {
            auto& subscriber = mSubscribers[subscribersDone + s];
            subscriber.pipeline->RenderSubscriber(subscriber.sub, camera->mVulkanScissor);
         }

         if (level != LastLevel(mRelevantLevels)) {
            // Clear depth after rendering this level (if not last)     
            const VkClearRect rect {camera->mVulkanScissor, 0, 1};
            vkCmdClearAttachments(config.mCommands, 1, &config.mDepthSweep, 1, &rect);
         }

         subscribersDone += *subscriberCountPerLevel;
         ++subscriberCountPerLevel;
      }

      // Main pass ends                                                 
      vkCmdEndRenderPass(config.mCommands);
   }
}

/// Get the style of a layer                                                  
///   @return the layer style                                                 
VulkanLayer::Style VulkanLayer::GetStyle() const noexcept {
   return mStyle;
}

/// Get the window of a layer                                                 
///   @return the window interface                                            
Things::Window const* VulkanLayer::GetWindow() const noexcept {
   return Mut(mProducer)->GetWindow();
}
