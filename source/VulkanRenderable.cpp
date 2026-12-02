///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "Vulkan.hpp"
#include <Langulus/CppAPI/Physical.hpp>
#include <map>
#include <algorithm>
#include <tuple>

/// LOCAL (not upstream): renderer-wide caches of VRAM content and pipelines,
/// keyed by the content they were made from. Refresh() detaches everything,
/// and the factories don't find the equal descriptors on wip, so every part
/// change (e.g. a reel slot swapping its Image) created a new pipeline -
/// shader compilation, a new descriptor pool, a texture upload - until the
/// GPU resources ran out. Content shared between Things (one mesh, the
/// resource images) now reuses what was made for it.
namespace LocalCache
{
   using PipelineKey = std::tuple<const void*, const void*, const void*, const void*>;
   inline std::map<const void*, VulkanGeometry*> Geometry;
   inline std::map<const void*, VulkanTexture*> Texture;
   inline std::map<PipelineKey, VulkanPipeline*> Pipeline;
}


/// Descriptor constructor                                                    
///   @param producer the renderable producer                                 
///   @param descriptor the renderable descriptor                             
VulkanRenderable::VulkanRenderable(VulkanLayer const* producer, Neat const& descriptor)
   : Downcastable {this} 
   , ProducedFrom {producer, descriptor} {
   VERBOSE_VULKAN("Initializing...");
   Couple(descriptor);
   // LOCAL (not upstream): see VulkanLayer::mAllRenderables
   Mut(mProducer)->mAllRenderables.push_back(this);
   VERBOSE_VULKAN("Initialized");
}

VulkanRenderable::~VulkanRenderable() {
   auto& all = Mut(mProducer)->mAllRenderables;
   all.erase(std::remove(all.begin(), all.end(), this), all.end());
   Detach();
}

/// Reset the renderable, releasing all used content and pipelines            
void VulkanRenderable::Detach() {
   for (auto& lod : mLOD) {
      lod.mGeometry.Reset();
      lod.mTexture.Reset();
      lod.mPipeline.Reset();
   }

   mMaterialContent.Reset();
   mGeometryContent.Reset();
   mTextureContent.Reset();
   mInstances.Reset();
   mPredefinedPipeline.Reset();
   ProducedFrom<VulkanLayer>::Teardown();
}

/// Get the renderer                                                          
///   @return a pointer to the renderer                                       
VulkanRenderer* VulkanRenderable::GetRenderer() const noexcept {
   return Mut(Mut(GetProducer())->GetProducer());
}

/// Get VRAM geometry corresponding to an octave of this renderable           
/// This is the point where content might be generated upon request           
///   @param lod information used to extract the best LOD                     
///   @return the VRAM geometry or nullptr if content is not available        
VulkanGeometry* VulkanRenderable::GetGeometry(LOD const& lod) const {
   const auto i = lod.GetAbsoluteIndex();
   if (not mLOD[i].mGeometry and mGeometryContent) {
      const void* key = static_cast<const Things::Mesh*>(*mGeometryContent);
      if (auto found = LocalCache::Geometry.find(key); found != LocalCache::Geometry.end()) {
         mLOD[i].mGeometry = found->second;
         return found->second;
      }
      // Cache geometry to VRAM                                         
      // LOCAL (not upstream): a Ref argument is an "ambiguous         
      // construction" for Recipe - pass the raw pointer, keep the Ref    
      const auto content = mGeometryContent->GetLOD(lod);
      Verbs::Create creator {
         Recipe::Of(MetaDataOf<VulkanGeometry>(),
            static_cast<const Things::Mesh*>(*content))
      };
      // LOCAL (not upstream): the producer is the layer, which only    
      // makes cameras/renderables/lights - VRAM content is the renderer's
      GetRenderer()->Create(creator);
      mLOD[i].mGeometry = creator->template As<VulkanGeometry*>();
      LocalCache::Geometry[key] = const_cast<VulkanGeometry*>(*mLOD[i].mGeometry);
   }

   return const_cast<VulkanGeometry*>(*mLOD[i].mGeometry);
}

/// Get VRAM texture corresponding to an octave of this renderable            
/// This is the point where content might be generated upon request           
///   @param lod information used to extract the best LOD                     
///   @return the VRAM texture or nullptr if content is not available         
VulkanTexture* VulkanRenderable::GetTexture(LOD const& lod) const {
   const auto i = lod.GetAbsoluteIndex();
   if (not mLOD[i].mTexture and mTextureContent) {
      const void* key = static_cast<const Things::Image*>(*mTextureContent);
      if (auto found = LocalCache::Texture.find(key); found != LocalCache::Texture.end()) {
         mLOD[i].mTexture = found->second;
         return found->second;
      }
      // Cache texture to VRAM                                          
      // LOCAL (not upstream): see GetGeometry                         
      // Image::GetLOD is a TODO() on wip (throws), so the whole image
      // is used for every LOD
      Verbs::Create creator {
         Recipe::Of(MetaDataOf<VulkanTexture>(),
            static_cast<const Things::Image*>(*mTextureContent))
      };
      // LOCAL (not upstream): the producer is the layer, which only    
      // makes cameras/renderables/lights - VRAM content is the renderer's
      GetRenderer()->Create(creator);
      mLOD[i].mTexture = creator->template As<VulkanTexture*>();
      LocalCache::Texture[key] = const_cast<VulkanTexture*>(*mLOD[i].mTexture);
   }

   return const_cast<VulkanTexture*>(*mLOD[i].mTexture);
}

/// Create GPU pipeline able to utilize geometry, textures and shaders        
///   @param lod information used to extract the best LOD                     
///   @param layer additional settings might be provided by the used layer    
///   @return the pipeline                                                    
VulkanPipeline* VulkanRenderable::GetOrCreatePipeline(
   LOD const& lod, VulkanLayer const* layer
) const {
   // Always return the predefined pipeline if available                
   if (mPredefinedPipeline)
      return const_cast<VulkanPipeline*>(*mPredefinedPipeline);

   // Always return the cached pipeline if available                    
   const auto i = lod.GetAbsoluteIndex();
   if (mLOD[i].mPipeline)
      return const_cast<VulkanPipeline*>(*mLOD[i].mPipeline);

   // Recipe a pipeline                                              
   // LOCAL (not upstream): reuse a pipeline made for the same content
   const LocalCache::PipelineKey cacheKey {
      mMaterialContent ? static_cast<const void*>(*mMaterialContent) : nullptr,
      mGeometryContent ? static_cast<const void*>(*mGeometryContent) : nullptr,
      mTextureContent  ? static_cast<const void*>(*mTextureContent)  : nullptr,
      layer
   };
   if (auto found = LocalCache::Pipeline.find(cacheKey); found != LocalCache::Pipeline.end()) {
      if (mMaterialContent)
         mPredefinedPipeline = found->second;
      else
         mLOD[i].mPipeline = found->second;
      return found->second;
   }

   bool usingGlobalPipeline = false;
   auto recipe = Recipe::For<VulkanPipeline>();
   if (mMaterialContent) {
      recipe << *mMaterialContent;
      usingGlobalPipeline = true;
   }
   else {
      if (mGeometryContent)
         recipe << *mGeometryContent->GetLOD(lod);
      if (mTextureContent)
         recipe << *mTextureContent;
   }

   // Add shaders if any such tag exists in unit environment          
   auto shader = SeekTag<Tags::Shader>();
   if (shader)
      recipe << shader;

   // Add colorization if available                                     
   auto color = SeekTag<Tags::Color>();
   if (color)
      recipe << color;

   // If at this point the recipe is empty, then nothing to draw     
   if (not recipe.GetDescriptor()) {
      Logger::Warning(this, ": No contents available for generating pipeline");
      return nullptr;
   }
   
   // Add the layer, too, if available                                  
   // This is intentionally added after the above check                 
   if (layer)
      recipe << layer;

   // Get, or create the pipeline                                       
   Verbs::Create creator {&recipe};
   GetRenderer()->Create(creator);
   creator->ForEachDeep([&](VulkanPipeline& p) {
      if (usingGlobalPipeline)
         mPredefinedPipeline = &p;
      else
         mLOD[i].mPipeline = &p;
   });

   auto result = mPredefinedPipeline
      ? const_cast<VulkanPipeline*>(*mPredefinedPipeline)
      : const_cast<VulkanPipeline*>(*mLOD[i].mPipeline);
   if (result)
      LocalCache::Pipeline[cacheKey] = result;
   return result;
}

/// Called when owner changes components/tags                               
void VulkanRenderable::Refresh() {
   // Just reset - new resources will be regenerated or reused upon     
   // request if they need be                                           
   Detach();

   // Gather all instances for this renderable, and calculate levels    
   mInstances.Clear();
   // LOCAL (not upstream): GatherParts<T>() converts Part* to T* through a
   // pointer morphism that is a TODO on wip (asserts), so gather by type and
   // cast each part.
   for (auto part : GatherParts<Seek::Here>(MetaDataOf<Things::Instance>())) {
      if (auto instance = dynamic_cast<const Things::Instance*>(*part))
         mInstances << instance;
   }
   if (mInstances)
      mLevelRange = mInstances[0]->GetLevel();
   else
      mLevelRange = {};

   for (auto instance : mInstances)
      mLevelRange.Embrace(instance->GetLevel());

   // Attempt extracting pipeline/material/geometry/textures from owners
   const auto pipeline = SeekPart<VulkanPipeline, Seek::Here>();
   if (pipeline) {
      mPredefinedPipeline = pipeline;
      return;
   }

   const auto material = SeekPart<Things::Material, Seek::Here>();
   if (material) {
      mMaterialContent = material;
      return;
   }

   const auto geometry = SeekPart<Things::Mesh, Seek::Here>();
   if (geometry)
      mGeometryContent = geometry;

   const auto texture = SeekPart<Things::Image, Seek::Here>();
   if (texture)
      mTextureContent = texture;
}
