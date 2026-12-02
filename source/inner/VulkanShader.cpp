///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "../Vulkan.hpp"
#include <Langulus/CppAPI/IO.hpp>
#include <shaderc/shaderc.hpp>

#if 0
   #define VERBOSE_SHADER(...) Logger::Verbose(this, __VA_ARGS__)
#else
   #define VERBOSE_SHADER(...) LANGULUS(NOOP)
#endif


/// Descriptor constructor                                                    
///   @param producer the shader producer                                     
///   @param descriptor the shader descriptor                                 
VulkanShader::VulkanShader(VulkanRenderer const* producer, Neat const& descriptor)
   : Downcastable {this} 
   , ProducedFrom {producer, descriptor} {
   // Configure the shader, but don't compile it yet                    
   descriptor.ForEachDeep(
      [this](const ShaderStage::Enum& stage) {
         mStage = stage;
      },
      [this](Things::File const& file) {
         // Create from file                                            
         mCode = file.ReadAs<Text>();
      },
      [this](Path const& path) {
         // Create from file path                                       
         const auto file = GetRuntime()->GetFile(path);
         if (file)
            mCode = file->ReadAs<Text>();
      },
      [this](Text const& code) {
         mCode = code;
      },
      [this](const Things::Material* material) {
         // Access input mappings                                       
         const auto index = RRate(RRate::StagesBegin + mStage).GetInputIndex();
         for (auto& attribute : material->GetInputs(index))
            AddInput(attribute);
      }
   );

   // LOCAL (not upstream): Neat::ForEachDeep looks buckets up by the     
   // lambdas' exact types and matched nothing here (code and stage were 
   // in the descriptor, but no lambda ran). Scan the buckets directly.  
   descriptor.ForEachData([this](Many const& bucket) {
      auto scan = [this](Many const& block) {
         if (not block.GetCount())
            return;
         if (not mCode and block.template IsExact<Text>())
            mCode = block.template As<Text>();
         else if (block.template IsExact<ShaderStage::Enum>())
            mStage = block.template As<ShaderStage::Enum>();
      };
      if (bucket.IsDeep())
         bucket.ForEach([&](Many const& inner) { scan(inner); });
      else
         scan(bucket);
      return Loop::Continue;
   });
}

/// Component destruction                                                     
VulkanShader::~VulkanShader() {
   if (mStageDescription.module) {
      vkDestroyShaderModule(
         Mut(mProducer)->mDevice, 
         mStageDescription.module, 
         nullptr
      );
   }
}

/// Compile the shader code                                                   
///   @return the compiled vulkan shader                                      
const Shader& VulkanShader::Compile() const {
   if (mCompiled)
      return mStageDescription;

   const auto device = Mut(mProducer)->mDevice;
   //const auto startTime = SteadyClock::Now();

   // Compiling with optimizing                                         
   shaderc::Compiler compiler;
   shaderc::CompileOptions options;

   static constexpr decltype(shaderc_glsl_infer_from_source) 
   ShadercStageMap[ShaderStage::Counter] {
      shaderc_glsl_vertex_shader,
      shaderc_glsl_geometry_shader,
      shaderc_glsl_tess_control_shader,
      shaderc_glsl_tess_evaluation_shader,
      shaderc_glsl_fragment_shader,
      shaderc_glsl_compute_shader
   };

   const auto kind = ShadercStageMap[mStage];

   // Like -DMY_DEFINE=1                                                
   //options.AddMacroDefinition("MY_DEFINE", "1");                      

   // Optimize                                                          
   const bool optimize = false; // TODO
   if (optimize)
      options.SetOptimizationLevel(shaderc_optimization_level_size);

   // Compile to binary                                                 
   const auto assembly = compiler.CompileGlslToSpv(
      mCode.GetRaw(), kind, "whatever", options
   );

   if (assembly.GetCompilationStatus() != shaderc_compilation_status_success) {
      Logger::Error(this, ": Shader Compilation Error: ", assembly.GetErrorMessage());
      Logger::Error(this, ": For shader:");
      Logger::Error(this, mCode);
      throw Exception("Shader compilation failed");
   }

   // Create the vulkan shader module                                   
   VkShaderModuleCreateInfo createInfo {};
   createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
   createInfo.codeSize = (assembly.cend() - assembly.cbegin()) * sizeof(Decay<decltype(assembly.cbegin())>);
   createInfo.pCode = assembly.cbegin();

   VkShaderModule shaderModule;
   if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS)
      throw Exception("vkCreateShaderModule failed");

   // Create the shader stage                                           
   mStageDescription = {};
   mStageDescription.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
   mStageDescription.stage = AsVkStage(mStage);
   mStageDescription.module = shaderModule;
   mStageDescription.pName = "main";
   mCompiled = true;
   
   VERBOSE_SHADER(Logger::Green, "Compiled shader in ", SteadyClock::now() - startTime);
   VERBOSE_SHADER(Logger::Green, mCode.Pretty());
   return mStageDescription;
}

/// Bind vertex input                                                         
///   @param input type to bind                                               
void VulkanShader::AddInput(const Tag& input) {
   // On non-vertex shaders - only populate the inputs without          
   // generating code                                                   
   switch (mStage) {
   case ShaderStage::Pixel:
      mInputs[Rate::Pixel.GetStageIndex()] << input;
      return;
   case ShaderStage::Geometry:
      mInputs[Rate::Primitive.GetStageIndex()] << input;
      return;
   case ShaderStage::Vertex:
      mInputs[Rate::Vertex.GetStageIndex()] << input;
      // Note this is the only case where we continue   after the switch
      break;
   default:
      return;
   }

   const auto uidx = static_cast<uint32_t>(mBindings.size());
   const auto meta = input.GetType();
   RTTI::DefinitionData::Base inputBase;
   VkFormat vkt = VK_FORMAT_UNDEFINED;

   // Single precision                                                  
   if (meta.GetBase(MetaDataOf<Vec4f>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<Vec3f>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<Vec2f>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<float>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   // Double precision                                                  
   else if (meta.GetBase(MetaDataOf<Vec4d>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<Vec3d>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<Vec2d>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   else if (meta.GetBase(MetaDataOf<double>(), 0, inputBase) and inputBase.binaryCompatible)
      vkt = AsVkFormat(DMeta {inputBase.type});
   
   if (vkt == VK_FORMAT_UNDEFINED)
      throw Exception("Unsupported base for shader attribute");

   // Then create the input bindings and attributes                     
   VertexBinding bindingDescription {};
   bindingDescription.binding = uidx;
   bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
   bindingDescription.stride = static_cast<uint32_t>(DMeta {inputBase.type}.GetSize());
   mBindings.push_back(bindingDescription);

   VertexAttribute attributeDescription {};
   attributeDescription.binding = uidx;
   attributeDescription.location = uidx;
   attributeDescription.format = vkt;
   mAttributes.push_back(attributeDescription);
}

/// Get the vertex stage index                                                
///   @return the vertex stage                                                
ShaderStage::Enum VulkanShader::GetStage() const noexcept {
   return mStage;
}

/// Get the shader code                                                       
Text const& VulkanShader::GetCode() const noexcept {
   return mCode;
}

/// Get a VkShaderStageFlagBits corresponding the this shader's stage         
///   @return the flag                                                        
VkShaderStageFlagBits VulkanShader::GetStageFlagBit() const noexcept {
   static constexpr VkShaderStageFlagBits StageMap[ShaderStage::Counter] {
      VK_SHADER_STAGE_VERTEX_BIT,
      VK_SHADER_STAGE_GEOMETRY_BIT,
      VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
      VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
      VK_SHADER_STAGE_FRAGMENT_BIT,
      VK_SHADER_STAGE_COMPUTE_BIT
   };

   return StageMap[mStage];
}

/// Get the rate index of the shader stage                                    
///   @return the rate                                                        
RRate VulkanShader::GetRate() const noexcept {
   return mStage + RRate::StagesBegin;
}

/// Get a vertex input descriptor for vulkan use                              
///   @return the descriptor                                                  
VertexInput VulkanShader::CreateVertexInputState() const noexcept {
   VertexInput result {};
   result.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
   result.vertexBindingDescriptionCount = static_cast<uint32_t>(mBindings.size());
   result.pVertexBindingDescriptions = mBindings.data();
   result.vertexAttributeDescriptionCount = static_cast<uint32_t>(mAttributes.size());
   result.pVertexAttributeDescriptions = mAttributes.data();
   return result;
}

// in order to mix standard rasterizer with ray marcher we must first linearize depth
// uniform float near;
//uniform float far;
//float LinearizeDepth(float depth) {
//   float z = depth * 2.0 - 1.0; // back to NDC
//   return (2.0 * near * far) / (far + near - z * (far - near));
//}
// ... float depth = LinearizeDepth(gl_FragCoord.z);
// https://computergraphics.stackexchange.com/questions/7674/how-to-align-ray-marching-on-top-of-traditional-3d-rasterization