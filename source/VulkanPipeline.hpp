///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#pragma once
#include "inner/UBO.hpp"
#include "inner/VulkanTexture.hpp"
#include "VulkanClip.hpp"
#include <Langulus/CppAPI/Mesh.hpp>
#include <Langulus/CppAPI/IO.hpp>


///                                                                           
///   Pipeline subscriber                                                     
struct PipeSubscriber {
   uint32_t offsets[RRate::DynamicUniformCount] {};
   uint32_t samplerSet  = 0;
   uint32_t geometrySet = 0;
   size_t clipStack = 0;
};


///                                                                           
///   Vulkan pipeline                                                         
struct VulkanPipeline : Things::Graphics, ProducedFrom<VulkanRenderer> {
   using CTTI_Abstract  = No;
   using CTTI_Bases     = Things::Graphics;

private:
   using Bindings = TMany<VkDescriptorSetLayoutBinding>;

   void CreateDescriptorLayoutAndSet(Bindings const&, UBOLayout*, VkDescriptorSet*);
   void CreateUniformBuffers();
   void CreateNewSamplerSet();
   void CreateNewGeometrySet();

   TMany<TMany<Tag>> mUniforms;

   // Shaders                                                           
   Ref<const VulkanShader> mStages[ShaderStage::Counter];
   // The graphics pipeline                                             
   VkOwn<VkPipeline> mPipeline;
   // The rendering pipeline layout                                     
   VkOwn<VkPipelineLayout> mPipeLayout;

   // Pool for UBO sets                                                 
   VkOwn<VkDescriptorPool> mUBOPool;

   // UBO set layouts                                                   
   VkOwn<UBOLayout> mStaticUBOLayout;
   VkOwn<UBOLayout> mDynamicUBOLayout;
   VkOwn<UBOLayout> mSamplersUBOLayout;

   // Sets of uniform buffer objects                                    
   VkOwn<VkDescriptorSet> mStaticUBOSet;
   VkOwn<VkDescriptorSet> mDynamicUBOSet;

   // Uniform buffer objects for each RefreshRate                       
   DataUBO<false> mStaticUBO[RRate::StaticUniformCount ];
   DataUBO<true> mDynamicUBO[RRate::DynamicUniformCount];
   // Views into mDynamicUBO must not retain this pipeline's own allocation.
   std::vector<DataUBO<true>*> mRelevantDynamicDescriptors;

   // Sets and samplers for textures                                    
   TMany<SamplerUBO> mSamplerUBO;

   // Vertex input descriptor                                           
   VertexInput mInput {};
   // Vertex input assembly descriptor                                  
   VertexAssembly mAssembly {};
   // Topology                                                          
   VkPrimitiveTopology mPrimitive {VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
   // Blending mode (participates in hash)                              
   BlendMode mBlendMode {BlendMode::Alpha};
   // Toggle depth testing and writing
   bool mDepth {true};

   // LOCAL (not upstream): built-in 2D path - hand-written GLSL instead
   // of the Mod-Assets-Materials generator (unfinished on wip)
   bool mBuiltin2D {false};
   std::vector<VertexBinding> mBuiltinBindings;
   std::vector<VertexAttribute> mBuiltinAttributes;
   // Textured variant: one texture per pipeline (the pipeline recipe
   // already contains the image), bound as set 2, binding 0
   Ref<const VulkanTexture> mBuiltinTexture;
   VkOwn<UBOLayout> mBuiltinSamplerLayout;
   VkOwn<VkDescriptorSet> mBuiltinSamplerSet;
   void UseBuiltin2D(Things::Mesh const&, Things::Image const*);
   void CreateBuiltinSamplerSet();
   void BindBuiltinSamplerSet() const;

   // Subscribers                                                       
   TMany<PipeSubscriber> mSubscribers;
   std::vector<ClipStack> mClipStacks;
   void Bind() const;
   void Draw(PipeSubscriber const&) const;
   void ApplyClip(PipeSubscriber const&, VkRect2D) const;
   // LOCAL (not upstream): a per-frame cache of non-owning pointers. As a
   // TMany it reference-counted them, but SetUniform assigns through    
   // operator[] (no reference added) and Clear() released one anyway -> 
   // "Dead instance resurrection/overkill"                               
   std::vector<const VulkanGeometry*> mGeometries;

   static auto FromFile(Things::File const&) -> Recipe;
   static auto FromMesh(Things::Mesh const&) -> Recipe;
   static auto FromImage(Things::Image const&) -> Recipe;
   static auto FromCode(Text const&) -> Recipe;
   void GenerateShaders(Things::Material const&);

public:
   VulkanPipeline(VulkanRenderer const*, Neat const&);
   ~VulkanPipeline();

   void SetModelAndClips(LOD const&, Things::Thing const*, Mat4 const&);
   size_t RenderLevel(size_t, VkRect2D) const;
   void RenderSubscriber(PipeSubscriber const&, VkRect2D) const;
   void ResetUniforms();

   /// Set any kind of uniform                                                
   ///   @tparam RATE the rate of the tag to set                              
   ///   @tparam TRAIT the tag to set                                         
   ///   @tparam DATA the data to set                                         
   ///   @param value the value to use                                        
   ///   @param index the index of the uniform of this kind                   
   ///                used as ID only when setting a texture                  
   template<RRate RATE, CT::DefineTag TRAIT, class DATA>
   void SetUniform(const DATA& value, Offset index = 0) {
      if constexpr (::std::is_same_v<::std::remove_cvref_t<::std::remove_pointer_t<DATA>>, VulkanTexture>) {
         static_assert(RATE == Rate::Renderable,
            "Setting a texture requires Rate::Renderable");
         // LOCAL (not upstream): the built-in 2D path binds its texture once
         if (mBuiltin2D)
            return;
         // Set the sampler with the given index                        
         mSamplerUBO[mSubscribers[Index::Last].samplerSet].Set(value, index);
      }
      else if constexpr (::std::is_same_v<::std::remove_cvref_t<::std::remove_pointer_t<DATA>>, VulkanGeometry>) {
         static_assert(RATE == Rate::Renderable,
            "Setting a geometry stream requires Rate::Renderable");
         // Set the geometry stream                                     
         mGeometries[mSubscribers[Index::Last].geometrySet] = value;
      }
      else if constexpr (RATE.IsStaticUniform()) {
         // Set a static uniform                                        
         (void)index;
         constexpr auto rate = RATE.GetStaticUniformIndex();
         mStaticUBO[rate].template Set<TRAIT, DATA>(value);
      }
      else if constexpr (RATE.IsDynamicUniform()) {
         // Set a dynamic uniform                                       
         (void)index;
         constexpr auto rate = RATE.GetDynamicUniformIndex();
         mDynamicUBO[rate].template Set<TRAIT, DATA>(value);
      }
      else static_assert(false, "Unsupported uniform rate");
   }

   /// Push the current samplers and dynamic uniforms, advancing indices      
   ///   @tparam RATE the rate to push                                        
   ///   @tparam SUBSCRIBE whether or not to subscribe for batched draw       
   ///   @return the subscriber, if SUBSCRIBE is true and RATE is dynamic     
   template<RRate RATE, bool SUBSCRIBE = true>
   auto PushUniforms() {
      if constexpr (RATE.IsStaticUniform()) {
         // Pushing static uniforms does nothing                        
         IF_SAFE(Logger::Warning(
            "Trying to push a static uniform block"
            " - although not fatal, it's suboptimal doing that"
         ));
      }
      else if constexpr (RATE.IsDynamicUniform()) {
         // Push a dynamic rate                                         
         constexpr auto rate = RATE.GetDynamicUniformIndex();

         mDynamicUBO[rate].Push();

         if constexpr (RATE == Rate::Renderable) {
            // When pushing PerRenderable state, create new sampler set 
            // and a new geometry set for next SetUniform calls         
            CreateNewSamplerSet();
            CreateNewGeometrySet();
         }

         if constexpr (RATE == Rate::Instance) {
            // Push a new subscriber only on new instance               
            PipeSubscriber newSubscriber = mSubscribers[Index::Last];
            Offset i = 0;
            for (auto ubo : mRelevantDynamicDescriptors)
               newSubscriber.offsets[i++] = ubo->GetOffset();

            if constexpr (SUBSCRIBE)
               mSubscribers << newSubscriber;
            else {
               ::std::swap(mSubscribers[Index::Last], newSubscriber);
               return newSubscriber;
            }
         }
      }
      else static_assert(false, "Unsupported uniform rate to push");
   }

   /// Convert a rate to the corresponding UBO index                          
   ///   @param RATE - the rate to convert                                    
   ///   @return the relevant UBO index                                       
   template<RRate RATE>
   auto GetRelevantDynamicUBOIndexOfRate() const noexcept {
      constexpr auto r = RATE.GetDynamicUniformIndex();
      Offset rtoi = 0;
      for (Offset s = 0; s < r; ++s) {
         // Unused dynamic UBOs do not participate in offsets!          
         // Find what's the relevant index for 'r'                      
         if (mDynamicUBO[s].IsValid())
            ++rtoi;
      }
      return rtoi;
   }

   void UpdateUniformBuffers() const;
};
