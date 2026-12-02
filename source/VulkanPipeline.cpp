///                                                                           
/// Langulus::Module::Vulkan                                                  
/// Copyright (c) 2020 Dimo Markov <team@langulus.com>                        
/// Part of the Langulus framework, see https://langulus.com                  
///                                                                           
/// SPDX-License-Identifier: GPL-3.0-or-later                                 
///                                                                           
#include "Vulkan.hpp"
#include "LocalRunIn.hpp"
#include "LocalFindContent.hpp"


/// Descriptor constructor                                                    
///   @param producer the pipeline producer                                   
///   @param descriptor the pipeline descriptor                               
VulkanPipeline::VulkanPipeline(VulkanRenderer const* producer, Neat const& descriptor)
   : Downcastable {this}
   , ProducedFrom {producer, descriptor} {
   VERBOSE_VULKAN("Initializing graphics pipeline from: ", descriptor);
   mSubscribers.InsertDefault();
   mGeometries.push_back(nullptr);

   bool predefinedMaterial = false;
   if (auto layer = FindContent<VulkanLayer>(descriptor)) {
      if (layer->GetStyle() & VulkanLayer::Hierarchical)
         mDepth = false;
   }
   descriptor.ForEach(
      [this](VulkanLayer const& layer) {
         // Add layer preferences                                       
         if (layer.GetStyle() & VulkanLayer::Hierarchical)
            mDepth = false;
         return Loop::NextLoop;
      },
      [this, &predefinedMaterial](Things::Material const& material) {
         // Create from predefined material generator                   
         GenerateShaders(material);
         predefinedMaterial = true;
         return Loop::Break;
      }
   );

   // LOCAL (not upstream): meshes go through the built-in 2D shaders,
   // because the Materials generator can't produce them on wip yet
   const auto builtinMesh = predefinedMaterial
      ? nullptr : FindContent<Things::Mesh>(descriptor);
   if (builtinMesh)
      UseBuiltin2D(*builtinMesh, FindContent<Things::Image>(descriptor));
   else if (not predefinedMaterial) {
      // We must generate the material ourselves
      Recipe material;
      if (auto image = FindContent<Things::Image>(descriptor))
         material = FromImage(*image);
      else descriptor.ForEach(
         [&](Things::File const& file) {
            // Create from file                                         
            material = FromFile(file);
            return Loop::Break;
         },
         [&](Text const& text) {
            // Create from any text, including filenames and code       
            const auto file = GetRuntime()->GetFile(text);
            material = file ? FromFile(**file) : FromCode(text);
            return Loop::Break;
         },
         [&](Things::Mesh const& mesh) {
            // Adapt to a mesh                                          
            material = FromMesh(mesh);
            return Loop::Break;
         },
         [&](Things::Image const& image) {
            // Adapt to an image                                        
            material = FromImage(image);
            return Loop::Break;
         }
      );

      LglsAssert(material.GetDescriptor(),
         "Couldn't generate material request for pipeline");

      // Create the pixel shader output according to the rendering pass 
      // attachment format requirements                                 
      for (auto const& attachment : Mut(mProducer)->mPassAttachments) {
         switch (attachment.format) {
         case VK_FORMAT_B8G8R8A8_UNORM:
            // LOCAL (not upstream): a single tag argument is "ambiguous"
            // (asserts) - nest it explicitly
            material << Tags::Output {Langulus::Piecewise,
               Tags::Color {Rate::Pixel, MetaOf<RGBA>()}
            };
            break;
         case VK_FORMAT_D32_SFLOAT:
         case VK_FORMAT_D16_UNORM:
            // Skip depth                                               
            break;
         default:
            TODO();
         }
      }
      
      // Now create generator, and the pipeline from it                 
      VERBOSE_VULKAN("Pipeline material will be generated from: ", material);
      Verbs::Create creator {Abandon(material)};
      Mut(producer)->RunIn(creator)->ForEach(
         [this](Things::Material const& generator) {
            GenerateShaders(generator);
         }
      );
   }

   // Proceed with initializing the pipeline                            
   const auto device = Mut(mProducer)->mDevice;

   // Copy the viewport state                                           
   VkViewport viewport {};
   VkRect2D scissor {};
   VkPipelineViewportStateCreateInfo viewportState {};
   viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
   viewportState.viewportCount = 1;
   viewportState.pViewports = &viewport;
   viewportState.scissorCount = 1;
   viewportState.pScissors = &scissor;

   // Tweak the rasterizer                                              
   VkPipelineRasterizationStateCreateInfo rasterizer {};
   rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
   rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
   if (mStages[ShaderStage::Vertex]) {
      // Override polygon mode if a vertex shader stage is available    
      switch (mPrimitive) {
      case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:
         rasterizer.polygonMode = VK_POLYGON_MODE_POINT;
         break;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN:
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST:
         rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
         break;
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
         rasterizer.polygonMode = VK_POLYGON_MODE_LINE;
         break;
      default:
         LglsError("Unsupported primitive");
      }
   }
   //rasterizer.polygonMode = VK_POLYGON_MODE_LINE; //for debuggery
   // LOCAL (not upstream): 2D sprites may be mirrored - don't cull them
   rasterizer.cullMode = mBuiltin2D ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
   rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

   // These are relevant if polygonMode is VK_POLYGON_MODE_LINE         
   rasterizer.lineWidth = 1.0f;

   // Setup the antialiasing/supersampling mode                         
   VkPipelineMultisampleStateCreateInfo multisampling {};
   multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
   multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

   // Define the color blending state                                   
   VkPipelineColorBlendAttachmentState colorBlendAttachment {};
   colorBlendAttachment.colorWriteMask = 
      VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | 
      VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
   colorBlendAttachment.blendEnable = VK_TRUE;
   colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
   colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
   colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
   colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
   colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
   /*colorBlendAttachment.srcAlphaBlendFactor = VkBlendFactor::VK_BLEND_FACTOR_SRC_ALPHA;
   colorBlendAttachment.dstAlphaBlendFactor = VkBlendFactor::VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;*/
   //colorBlendAttachment.alphaBlendOp = VkBlendOp::VK_BLEND_OP_SUBTRACT;
   colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

   VkPipelineColorBlendStateCreateInfo colorBlending {};
   colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
   colorBlending.logicOpEnable = VK_FALSE;//TODO
   colorBlending.logicOp = VK_LOGIC_OP_COPY;
   colorBlending.attachmentCount = 1;
   colorBlending.pAttachments = &colorBlendAttachment;

   // Create the uniform buffers                                        
   CreateUniformBuffers();

   // Create the pipeline layouts                                       
   std::vector<UBOLayout> relevantLayouts {
      mStaticUBOLayout, mDynamicUBOLayout
   };

   if (mSamplersUBOLayout)
      relevantLayouts.push_back(mSamplersUBOLayout);
   else if (mBuiltinTexture) {
      // LOCAL (not upstream): the built-in textured variant
      CreateBuiltinSamplerSet();
      relevantLayouts.push_back(mBuiltinSamplerLayout);
   }

   VkPipelineLayoutCreateInfo pipelineLayoutInfo {};
   pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
   pipelineLayoutInfo.setLayoutCount = static_cast<uint32_t>(relevantLayouts.size());
   pipelineLayoutInfo.pSetLayouts = relevantLayouts.data();

   if (vkCreatePipelineLayout(device, &pipelineLayoutInfo, nullptr, &mPipeLayout.Get()))
      LglsError("Can't create pipeline layout");

   // Allow viewport to be dynamically set                              
   const VkDynamicState dynamicStates[] {
      VK_DYNAMIC_STATE_VIEWPORT,
      VK_DYNAMIC_STATE_SCISSOR
   };

   VkPipelineDynamicStateCreateInfo dynamicState {};
   dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
   dynamicState.dynamicStateCount = 2;
   dynamicState.pDynamicStates = dynamicStates;

   VkPipelineDepthStencilStateCreateInfo depthStencil {};
   depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
   depthStencil.depthTestEnable = mDepth ? VK_TRUE : VK_FALSE;
   depthStencil.depthWriteEnable = mDepth ? VK_TRUE : VK_FALSE;
   depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
   depthStencil.minDepthBounds = 0.0f;
   depthStencil.maxDepthBounds = 1.0f;

   // By default empty input and assembly states are used               
   mInput = {};
   mInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
   if (mBuiltin2D) {
      mInput.vertexBindingDescriptionCount = static_cast<uint32_t>(mBuiltinBindings.size());
      mInput.pVertexBindingDescriptions = mBuiltinBindings.data();
      mInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(mBuiltinAttributes.size());
      mInput.pVertexAttributeDescriptions = mBuiltinAttributes.data();
   }
   else if (mStages[ShaderStage::Vertex])
      mInput = mStages[ShaderStage::Vertex]->CreateVertexInputState();

   // Input assembly                                                    
   mAssembly = {};
   mAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
   mAssembly.topology = mPrimitive;
   mAssembly.primitiveRestartEnable = VK_FALSE;

   // Create the pipeline                                               
   TMany<Shader> stages;
   for (auto shader : mStages) {
      // LOCAL (not upstream): unused stages are empty Refs              
      if (shader)
         stages << shader->Compile();
   }

   VkGraphicsPipelineCreateInfo pipelineInfo {};
   pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
   pipelineInfo.pViewportState = &viewportState;
   pipelineInfo.pRasterizationState = &rasterizer;
   pipelineInfo.pMultisampleState = &multisampling;
   pipelineInfo.pColorBlendState = &colorBlending;
   pipelineInfo.pDepthStencilState = &depthStencil;
   pipelineInfo.stageCount = static_cast<uint32_t>(stages.GetCount());
   pipelineInfo.pStages = stages.GetRaw();
   pipelineInfo.pVertexInputState = &mInput;
   pipelineInfo.pInputAssemblyState = &mAssembly;
   pipelineInfo.pTessellationState = nullptr;
   pipelineInfo.layout = mPipeLayout;
   pipelineInfo.renderPass = Mut(mProducer)->mPass;
   pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
   pipelineInfo.pDynamicState = &dynamicState;

   if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &mPipeline.Get()))
      LglsError("Can't create graphical pipeline");
}

/// Pipeline destruction                                                      
VulkanPipeline::~VulkanPipeline() {
   // Destroy the uniform buffer objects                                
   mRelevantDynamicDescriptors.Clear();

   for (auto& ubo : mStaticUBO)
      ubo.Destroy();
   for (auto& ubo : mDynamicUBO)
      ubo.Destroy();

   mSamplerUBO.Reset();

   // Destroy uniform buffer object pool                                
   const auto device = Mut(mProducer)->mDevice;
   if (mUBOPool) {
      vkDestroyDescriptorPool(device, mUBOPool, nullptr);
      mUBOPool.Reset();
   }

   // Destroy pipeline                                                  
   if (mPipeline) {
      vkDestroyPipeline(device, mPipeline, nullptr);
      mPipeline.Reset();
   }

   // Destroy pipeline layout                                           
   if (mPipeLayout) {
      vkDestroyPipelineLayout(device, mPipeLayout, nullptr);
      mPipeLayout.Reset();
   }

   // Destroy every UBO layout                                          
   if (mStaticUBOLayout) {
      vkDestroyDescriptorSetLayout(device, mStaticUBOLayout, nullptr);
      mStaticUBOLayout.Reset();
   }
   if (mDynamicUBOLayout) {
      vkDestroyDescriptorSetLayout(device, mDynamicUBOLayout, nullptr);
      mDynamicUBOLayout.Reset();
   }
   if (mSamplersUBOLayout) {
      vkDestroyDescriptorSetLayout(device, mSamplersUBOLayout, nullptr);
      mSamplersUBOLayout.Reset();
   }
   if (mBuiltinSamplerLayout) {
      vkDestroyDescriptorSetLayout(device, mBuiltinSamplerLayout, nullptr);
      mBuiltinSamplerLayout.Reset();
   }
}

/// Create a pipeline from a file                                             
///   @param file the file interface                                          
Recipe VulkanPipeline::FromFile(Things::File const& file) {
   try {
      // Check if file is a text file, and attempt using it             
      return FromCode(file.ReadAs<Text>());
   }
   catch (...) { throw; }

   //TODO handle other kinds of files
}

/// Create a pipeline capable of rendering a mesh                             
///   @attention geometry will be generated, in order to access data types    
///   @param mesh the mesh content generator                                  
Recipe VulkanPipeline::FromMesh(Things::Mesh const& mesh) {
   // We use the geometry's properties to define a material             
   // generator, which we later use to initialize this pipeline         
   auto request = Recipe::Of(MetaDataOf<Things::Material>(), 
      Tags::Topology {mesh.GetTopology()}
   );

   Tags::Input inputs;
   const auto instances = mesh.GetData<Tags::Transform>();
   if (instances) {
      // Create geometry shader hardware instancing input               
      inputs << Tags::Transform {
         Rate::Primitive, instances->GetType()
      };
   }

   const auto positions = mesh.GetData<Tags::Place>();
   if (positions) {
      // Create a vertex position input and project it                  
      inputs << Tags::Place       {Rate::Vertex, positions->GetType()}
             << Tags::View        {Rate::Level,  positions->GetType()}
             << Tags::Projection  {Rate::Camera, positions->GetType()};

      // If not using hardware-instancing, use the Thing's instances    
      if (not instances) {
         inputs << Tags::Transform {
            Rate::Instance, positions->GetType()
         };
      }
   }
         
   const auto normals = mesh.GetData<Tags::Aim>();
   if (normals) {
      // Create a vertex normals input                                  
      inputs << Tags::Aim {
         Rate::Vertex, normals->GetType()
      };
   }
         
   const auto textureCoords = mesh.GetData<Tags::Sampler>();
   if (textureCoords) {
      // Create a vertex texture coordinates input                      
      inputs << Tags::Sampler {
         Rate::Vertex, textureCoords->GetType()
      };
   }
         
   const auto materialIds = mesh.GetData<Tags::Material>();
   if (materialIds) {
      // Create a vertex material ids input                             
      inputs << Tags::Material {
         Rate::Vertex, materialIds->GetType()
      };
   }

   if (inputs)
      request << Abandon(inputs);
   return Abandon(request);
}

/// Create a pipeline capable of rendering an image                           
///   @attention image will be generated, in order to access data types       
///   @param image the image content generator                                
Recipe VulkanPipeline::FromImage(Things::Image const& image) {
   // We use the image's properties to define a material                
   // generator, which we later use to initialize this pipeline         
   auto request = Recipe::Of(MetaDataOf<Things::Material>(), 
      Tags::Topology {MetaOf<Math::TriangleStrip>()}
   );

   const auto colors = image.GetData<Tags::Color>();
   if (colors) {
      // Create pixel shader texture input with the image view          
      request << Tags::Input {Langulus::Piecewise,
         Tags::Image {Rate::Pixel, image.GetView()}
      };
   }

   return request;
}

/// Initialize the pipeline from any code                                     
///   @param code the shader code                                             
Recipe VulkanPipeline::FromCode(Text const& code) {
   // We use the code to define a material generator, which we later    
   // use to initialize this pipeline                                   
   auto request = Recipe::Of(MetaDataOf<Things::Material>(), 
      Tags::Topology {MetaOf<Math::TriangleStrip>()},
      code
   );

   return request;
}

/// LOCAL (not upstream): built-in 2D shaders, used instead of the
/// Mod-Assets-Materials generator, whose node graph is unfinished on wip.
/// Draws a mesh with the instance transform in screen space (pixels, see
/// ScreenSpaceProjection in VulkanLayer.cpp) and a flat instance color.
/// Uniforms: set 1 binding 0 = Rate::Camera {Projection},
///           set 1 binding 3 = Rate::Instance {Transform, Color}.
/// Vertex input: binding 0 = positions (VulkanGeometry uploads them first).
///   @param mesh the mesh to draw
void VulkanPipeline::UseBuiltin2D(Things::Mesh const& mesh, Things::Image const* image) {
   mBuiltin2D = true;
   mPrimitive = AsVkPrimitive(mesh.GetTopology());

   // Vertex positions - only 2D or 3D float vectors are supported
   const auto positions = mesh.GetData<Tags::Place>();
   LglsAssert(positions, "Built-in 2D pipeline requires vertex positions");
   // Text from a literal doesn't own its memory - keep the GLSL static
   #define BUILTIN2D_VERTEX(INTYPE, TOVEC4) \
      "#version 450\n" \
      "layout(set = 1, binding = 0) uniform CameraUBO { mat4 projection; } camera;\n" \
      "layout(set = 1, binding = 3) uniform InstanceUBO { mat4 transform; vec4 color; } instance;\n" \
      "layout(location = 0) in " INTYPE " inPosition;\n" \
      "layout(location = 0) out vec4 outColor;\n" \
      "layout(location = 1) out vec2 outUV;\n" \
      "void main() {\n" \
      "   gl_Position = camera.projection * instance.transform * " TOVEC4 ";\n" \
      "   outColor = instance.color;\n" \
      "   outUV = inPosition.xy + 0.5;\n" \
      "}\n"
   static constexpr char Vertex2[] = BUILTIN2D_VERTEX("vec2", "vec4(inPosition, 0.0, 1.0)");
   static constexpr char Vertex3[] = BUILTIN2D_VERTEX("vec3", "vec4(inPosition, 1.0)");
   #undef BUILTIN2D_VERTEX

   static constexpr char Pixel[] =
      "#version 450\n"
      "layout(location = 0) in vec4 inColor;\n"
      "layout(location = 1) in vec2 inUV;\n"
      "layout(location = 0) out vec4 outColor;\n"
      "void main() {\n"
      "   outColor = inColor;\n"
      "}\n";

   static constexpr char PixelTextured[] =
      "#version 450\n"
      "layout(set = 2, binding = 0) uniform sampler2D tex;\n"
      "layout(location = 0) in vec4 inColor;\n"
      "layout(location = 1) in vec2 inUV;\n"
      "layout(location = 0) out vec4 outColor;\n"
      "void main() {\n"
      "   outColor = texture(tex, inUV) * inColor;\n"
      "}\n";

   VkFormat format {};
   const char* vertexCode {};
   if (positions->CastsTo<Vec2f>()) {
      format = VK_FORMAT_R32G32_SFLOAT;
      vertexCode = Vertex2;
   }
   else if (positions->CastsTo<Vec3f>()) {
      format = VK_FORMAT_R32G32B32_SFLOAT;
      vertexCode = Vertex3;
   }
   else LglsError("Built-in 2D pipeline: unsupported position type");

   VertexBinding binding {};
   binding.binding = 0;
   binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
   binding.stride = static_cast<uint32_t>(positions->GetStride());
   mBuiltinBindings.push_back(binding);

   VertexAttribute attribute {};
   attribute.binding = 0;
   attribute.location = 0;
   attribute.format = format;
   mBuiltinAttributes.push_back(attribute);

   // Uniforms, consumed by CreateUniformBuffers
   auto uniform = [](TMeta tag, DMeta type) {
      Tag t;
      t.SetTag(tag);
      t.SetType(type);
      return t;
   };

   mUniforms.Clear();
   for (Offset i = 0; i < RRate::InputCount; ++i)
      mUniforms << TMany<Tag> {};
   mUniforms[Rate::Camera.GetInputIndex()] << uniform(
      MetaTagOf<Tags::Projection>(), MetaDataOf<Mat4>());
   mUniforms[Rate::Instance.GetInputIndex()] << uniform(
      MetaTagOf<Tags::Transform>(), MetaDataOf<Mat4>());
   mUniforms[Rate::Instance.GetInputIndex()] << uniform(
      MetaTagOf<Tags::Color>(), MetaDataOf<Vec4f>());

   auto makeShader = [&](ShaderStage::Enum stage, const char* code) {
      Verbs::Create creator {
         Recipe::Of(MetaDataOf<VulkanShader>(), stage, Text {code})
      };
      Mut(mProducer)->Create(creator);
      auto vkshader = creator->template As<const VulkanShader*>();
      const_cast<VulkanShader*>(vkshader)->SetStage(stage);
      LglsAssert(vkshader->GetCode(), "Built-in shader code didn't arrive");
      mStages[stage] = vkshader;
   };

   makeShader(ShaderStage::Vertex, vertexCode);

   if (image) {
      // Upload the texture (the renderer's factory reuses it)
      Verbs::Create creator {Recipe::Of(MetaDataOf<VulkanTexture>(), image)};
      Mut(mProducer)->Create(creator);
      mBuiltinTexture = creator->template As<const VulkanTexture*>();
      makeShader(ShaderStage::Pixel, PixelTextured);
   }
   else makeShader(ShaderStage::Pixel, Pixel);
}

/// LOCAL (not upstream): the built-in textured pipeline's sampler set -
/// a single combined image sampler at set 2, binding 0, written once
void VulkanPipeline::CreateBuiltinSamplerSet() {
   Bindings bindings;
   VkDescriptorSetLayoutBinding binding {};
   binding.binding = 0;
   binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
   binding.descriptorCount = 1;
   binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
   bindings << binding;
   CreateDescriptorLayoutAndSet(bindings,
      &mBuiltinSamplerLayout.Get(), &mBuiltinSamplerSet.Get());

   VkDescriptorImageInfo info {};
   info.sampler = mBuiltinTexture->GetSampler();
   info.imageView = mBuiltinTexture->GetImageView();
   info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

   VkWriteDescriptorSet write {};
   write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   write.dstSet = mBuiltinSamplerSet;
   write.dstBinding = 0;
   write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
   write.descriptorCount = 1;
   write.pImageInfo = &info;
   vkUpdateDescriptorSets(Mut(mProducer)->mDevice, 1, &write, 0, nullptr);
}

/// LOCAL (not upstream): bind the built-in texture, if any
void VulkanPipeline::BindBuiltinSamplerSet() const {
   if (not mBuiltinSamplerSet)
      return;
   vkCmdBindDescriptorSets(
      Mut(mProducer)->GetRenderCB(),
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      mPipeLayout, 2, 1, &mBuiltinSamplerSet.Get(), 0, nullptr
   );
}

/// Use material generator to generate all shader stages as GLSL
///   @param material the content to use                                      
void VulkanPipeline::GenerateShaders(Things::Material const& material) {
   const auto shaders = material.GetDataList<Tags::Shader>();
   LglsAssert(shaders, "No shaders provided in material");

   for (auto stage : *shaders) {
      // Create a vulkan shader for each material-provided shader       
      Verbs::Create creator {Recipe::Of(MetaDataOf<VulkanShader>(), stage)};
      Mut(mProducer)->Create(creator);
      auto vkshader = creator->template As<const VulkanShader*>();
      mStages[vkshader->GetStage()] = vkshader;
   }
}

/// Create a UBO descriptor set                                               
///   @param bindings the bindings to combine in a single layout              
///   @param layout [out] the resulting layout                                
///   @param set [out] the resulting set                                      
void VulkanPipeline::CreateDescriptorLayoutAndSet(
   Bindings const& bindings, UBOLayout* layout, VkDescriptorSet* set
) {
   const auto device = Mut(mProducer)->mDevice;

   // Combine all bindings in a single layout                           
   VkDescriptorSetLayoutCreateInfo layoutInfo {};
   layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
   layoutInfo.bindingCount = static_cast<uint32_t>(bindings.GetCount());
   layoutInfo.pBindings = bindings.GetRaw();

   if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, layout))
      LglsError("vkCreateDescriptorSetLayout failed");

   // Create a descriptor set                                           
   VkDescriptorSetAllocateInfo allocInfo {};
   allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
   allocInfo.descriptorPool = mUBOPool;
   allocInfo.descriptorSetCount = 1;
   allocInfo.pSetLayouts = layout;

   if (vkAllocateDescriptorSets(device, &allocInfo, set))
      LglsError("vkAllocateDescriptorSets failed");
}

/// Create a new sampler set                                                  
void VulkanPipeline::CreateNewSamplerSet() {
   if (not mSamplersUBOLayout)
      return;

   // If last two samplers match, there is not need to create new one   
   // Just reuse the last one                                           
   if (mSamplerUBO.GetCount() > 1 and mSamplerUBO[mSamplerUBO.GetCount() - 1] == mSamplerUBO[mSamplerUBO.GetCount() - 2])
      return;

   // Copy the previous sampler set                                     
   // This will copy the samplers layout                                
   mSamplerUBO << mSamplerUBO[Index::Last];
   auto& ubo = mSamplerUBO[Index::Last];
   ubo.mSamplersUBOSet.Reset();

   // Create a new descriptor set                                       
   VkDescriptorSetAllocateInfo allocInfo {};
   allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
   allocInfo.descriptorPool = mUBOPool;
   allocInfo.descriptorSetCount = 1;
   allocInfo.pSetLayouts = &mSamplersUBOLayout.Get();

   if (vkAllocateDescriptorSets(Mut(mProducer)->mDevice, &allocInfo, &ubo.mSamplersUBOSet.Get())) {
      LglsError(
         "vkAllocateDescriptorSets failed - either reserve more "
         "items in descriptor pool, or make more pools on demand"
      );
   }

   mSubscribers[Index::Last].samplerSet =
      static_cast<uint32_t>(mSamplerUBO.GetCount() - 1);
}

/// Create a new geometry set                                                 
void VulkanPipeline::CreateNewGeometrySet() {
   // If last two geometries match, there is not need to create new one 
   // Just reuse the last one                                           
   if (mGeometries.size() > 1 and mGeometries[mGeometries.size() - 1] == mGeometries[mGeometries.size() - 2])
      return;

   // For now, only cached geometry is kept, no real set of             
   // properties is required per geometry                               
   // LOCAL (not upstream): plain vector - see VulkanPipeline.hpp        
   mGeometries.push_back(nullptr);
   mSubscribers[Index::Last].geometrySet =
      static_cast<uint32_t>(mGeometries.size() - 1);
}

/// Create uniform buffers                                                    
void VulkanPipeline::CreateUniformBuffers() {
   const auto device = Mut(mProducer)->mDevice;
   LglsAssert(mUniforms, "No uniforms/inputs provided by generator");

   // Create descriptor pools                                           
   static constinit VkDescriptorPoolSize poolSizes[] {
      { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         RRate::StaticUniformCount  },
      { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, RRate::DynamicUniformCount },
      { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8 },
      { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8 },
      { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 8 }
   };

   // All sets use the same pool                                        
   VkDescriptorPoolCreateInfo pool {};
   pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
   pool.poolSizeCount = sizeof(poolSizes) / sizeof(VkDescriptorPoolSize);
   pool.pPoolSizes = poolSizes;
   pool.maxSets = 8;
   pool.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;

   if (vkCreateDescriptorPool(device, &pool, nullptr, &mUBOPool.Get())) {
      LglsError("Can't create UBO pool, so creation of vulkan material fails");
   }

   // Create the static sets (0)                                        
   {
      // For each static uniform rate (set = 0)...                      
      Bindings bindings;
      for (Count rate = 0; rate < RRate::StaticUniformCount; ++rate) {
         auto& ubo = mStaticUBO[rate];

         // Add relevant inputs                                         
         const auto index = RRate(RRate::StaticUniformBegin + rate).GetInputIndex();
         for (auto const& tag : mUniforms[index]) {
            if (tag.template IsTag<Tags::Image>())
               continue;
            ubo.mUniforms << Uniform {0, tag};
         }

         if (!ubo.mUniforms)
            continue;

         // Find out where the UBO is used                              
         //TODO precompute this in art module!!!
         /*for (auto& uniform : ubo.mUniforms) {
            for (const auto stage : mStages) {
               if (stage->GetCode().Find(GLSL {uniform.mTrait.GetTag()}))
                  ubo.mStages |= stage->GetStageFlagBit();
            }
         }*/

         // Allocate VRAM for the buffer and copy initial values if any 
         ubo.Create(Mut(mProducer));

         // Create the binding for this rate                            
         VkDescriptorSetLayoutBinding binding {};
         binding.binding = decltype(binding.binding) (rate);
         binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
         binding.descriptorCount = 1;
         // LOCAL (not upstream): stage detection above is commented out,
         // so mStages stays 0 and no stage could read the UBO
         binding.stageFlags = ubo.mStages ? ubo.mStages
            : (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
         bindings << binding;
      }

      CreateDescriptorLayoutAndSet(bindings, &mStaticUBOLayout.Get(), &mStaticUBOSet.Get());
   }

   // Create the dynamic sets (0)                                       
   {
      Bindings bindings;
      for (Offset rate = 0; rate < RRate::DynamicUniformCount; ++rate) {
         auto& ubo = mDynamicUBO[rate];

         // Add relevant inputs                                         
         const auto index = RRate(RRate::DynamicUniformBegin + rate).GetInputIndex();
         for (auto const& tag : mUniforms[index]) {
            if (tag.template IsTag<Tags::Image>())
               continue;
            ubo.mUniforms << Uniform {0, tag};
         }

         if (not ubo.mUniforms)
            continue;

         // Find out where the UBO is used                              
         //TODO precompute this in art module!!!
         /*for (auto& uniform : ubo.mUniforms) {
            for (const auto stage : mStages) {
               if (stage->GetCode().Find(GLSL {uniform.mTrait.GetTag()}))
                  ubo.mStages |= stage->GetStageFlagBit();
            }
         }*/

         // Allocate VRAM for the buffer and copy initial values if any 
         ubo.Create(Mut(mProducer));

         // Create the binding for this rate                            
         VkDescriptorSetLayoutBinding binding {};
         binding.binding = decltype(binding.binding) (rate);
         binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
         binding.descriptorCount = 1;
         // LOCAL (not upstream): see the static set above
         binding.stageFlags = ubo.mStages ? ubo.mStages
            : (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
         bindings << binding;
         mRelevantDynamicDescriptors << &ubo;
      }

      CreateDescriptorLayoutAndSet(bindings, &mDynamicUBOLayout.Get(), &mDynamicUBOSet.Get());
   }

   // Finally, set the samplers for Rate::PerRenderable only (set = 2) 
   {
      // Add relevant inputs                                            
      SamplerUBO ubo;
      for (auto const& tag : mUniforms[Rate::Renderable.GetInputIndex()]) {
         if (not tag.template IsTag<Tags::Image>())
            continue;
         ubo.mUniforms << Uniform {0, tag};
      }

      if (ubo.mUniforms) {
         // Set any default samplers if available                       
         Bindings bindings;
         ubo.Create(Mut(mProducer), mUBOPool);

         for (auto& uniform : ubo.mUniforms) {
            // Find out where the UBO is used                           
            VkShaderStageFlags mask {};
            //TODO precompute this in art module!!!
            /*for (const auto stage : mStages) {
               const auto token = 
                  GLSL {uniform.mTrait.GetTag()}
                + GLSL {bindings.GetCount()};

               if (stage->GetCode().Find(token))
                  mask |= stage->GetStageFlagBit();
            }*/

            // Create the bindings for each texture                     
            VkDescriptorSetLayoutBinding binding {};
            binding.binding = static_cast<uint32_t>(bindings.GetCount());
            binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            binding.descriptorCount = 1;
            // LOCAL (not upstream): see the static set above
            binding.stageFlags = mask ? mask : VK_SHADER_STAGE_FRAGMENT_BIT;
            bindings << binding;
         }

         mSamplerUBO << Abandon(ubo);

         CreateDescriptorLayoutAndSet(
            bindings, 
            &mSamplersUBOLayout.Get(), 
            &mSamplerUBO[Index::Last].mSamplersUBOSet.Get()
         );
      }
   }

   UpdateUniformBuffers();
}

/// Upload uniform buffers to VRAM                                            
void VulkanPipeline::UpdateUniformBuffers() const {
   BufferUpdates writes;

   // Gather required static updates                                    
   uint32_t binding {};
   for (auto& it : mStaticUBO) {
      it.Update(binding, mStaticUBOSet, writes);
      ++binding;
   }

   // Gather required dynamic updates                                   
   binding = 0;
   for (auto& it : mDynamicUBO) {
      it.Update(binding, mDynamicUBOSet, writes);
      ++binding;
   }

   // Gather required sampler set updates                               
   for (auto& samplerSet : mSamplerUBO)
      samplerSet.Update(writes);

   if (writes) {
      // Commit all gathered updates to VRAM                            
      vkUpdateDescriptorSets(
         Mut(mProducer)->mDevice,
         static_cast<uint32_t>(writes.GetCount()),
         writes.GetRaw(), 0, nullptr
      );
   }
}

/// Draw all subscribers of a given level (used in batched rendering)         
///   @param offset the subscriber to start from                              
///   @return the number of rendered subscribers                              
Count VulkanPipeline::RenderLevel(Offset offset) const {
   // Bind the pipeline                                                 
   vkCmdBindPipeline(
      Mut(mProducer)->GetRenderCB(), 
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      mPipeline
   );

   // Bind static uniform buffer (set 0)                                
   vkCmdBindDescriptorSets(
      Mut(mProducer)->GetRenderCB(),
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      mPipeLayout, 0, 1, &mStaticUBOSet.Get(), 0, nullptr
   );

   // Get the initial state to check for interrupts                     
   auto const& initial = mSubscribers[offset];
   const auto r = GetRelevantDynamicUBOIndexOfRate<Rate::Level>();
   // LOCAL (not upstream): r is where the Level UBO would be among the  
   // relevant ones - if it's unused, slot r belongs to a higher rate    
   // (e.g. Instance), and every second subscriber "changed level"       
   const auto upTo = r + (mDynamicUBO[Rate::Level.GetDynamicUniformIndex()].IsValid() ? 1 : 0);

   // And for each subscriber...                                        
   Offset i = offset;
   for (; i < mSubscribers.GetCount() - 1; ++i) {
      auto& sub = mSubscribers[i];

      // Abort immediately on lower than level rate change              
      for (Offset s = 0; s < upTo; ++s) {
         if (initial.offsets[s] != sub.offsets[s])
            return i;
      }

      // Bind dynamic uniform buffers (set 1)                           
      vkCmdBindDescriptorSets(
         Mut(mProducer)->GetRenderCB(),
         VK_PIPELINE_BIND_POINT_GRAPHICS,
         mPipeLayout, 1, 1, &mDynamicUBOSet.Get(),
         static_cast<uint32_t>(mRelevantDynamicDescriptors.GetCount()),
         sub.offsets
      );

      // Bind the sampler states (set 2)                                
      //TODO optimize this via push constants, instead of using a       
      // dedicated sampler set for each draw call :(                    
      // read more about the forementioned implementation:              
      // http://kylehalladay.com/blog/tutorial/vulkan/2018/01/28/Textue-Arrays-Vulkan.html
      if (mSamplersUBOLayout) {
         vkCmdBindDescriptorSets(
            Mut(mProducer)->GetRenderCB(),
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            mPipeLayout, 2, 1, 
            &mSamplerUBO[sub.samplerSet].mSamplersUBOSet.Get(),
            0, nullptr
         );
      }

      BindBuiltinSamplerSet();
      if (mGeometries[sub.geometrySet]) {
         // Vertex/index buffers available, draw them                   
         //TODO bind any geometry-dependent uniforms here               
         mGeometries[sub.geometrySet]->Bind();
         mGeometries[sub.geometrySet]->Render();
      }
      else {
         // No geometry available, so simulate a triangle draw          
         // Pipelines usually have a streamless vertex shader bound in  
         // such cases, that draws a zoomed in fullscreen triangle      
         auto cmdbuffer = Mut(mProducer)->GetRenderCB();
         vkCmdDraw(cmdbuffer, 3, 1, 0, 0);
      }
   }

   return i;
}

/// Draw a single subscriber (used in hierarchical drawing)                   
///   @param sub the subscriber to render                                     
///   @attention sub should contain byte offsets for this pipeline's UBOs     
void VulkanPipeline::RenderSubscriber(PipeSubscriber const& sub) const {
   // Bind the pipeline                                                 
   vkCmdBindPipeline(
      Mut(mProducer)->GetRenderCB(), 
      VK_PIPELINE_BIND_POINT_GRAPHICS, 
      mPipeline
   );

   // Bind static uniform buffer (set 0)                                
   vkCmdBindDescriptorSets(
      Mut(mProducer)->GetRenderCB(),
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      mPipeLayout, 0, 1, &mStaticUBOSet.Get(), 0, nullptr
   );

   // Bind dynamic uniform buffers (set 1)                              
   vkCmdBindDescriptorSets(
      Mut(mProducer)->GetRenderCB(),
      VK_PIPELINE_BIND_POINT_GRAPHICS,
      mPipeLayout, 1, 1, &mDynamicUBOSet.Get(),
      static_cast<uint32_t>(mRelevantDynamicDescriptors.GetCount()),
      sub.offsets
   );

   // Bind the sampler states (set 2)                                   
   //TODO optimize this via push constants, instead of using a          
   // dedicated sampler set for each draw call :(                       
   // read more about the forementioned implementation:                 
   // http://kylehalladay.com/blog/tutorial/vulkan/2018/01/28/Textue-Arrays-Vulkan.html
   if (mSamplersUBOLayout) {
      vkCmdBindDescriptorSets(
         Mut(mProducer)->GetRenderCB(),
         VK_PIPELINE_BIND_POINT_GRAPHICS,
         mPipeLayout, 2, 1, 
         &mSamplerUBO[sub.samplerSet].mSamplersUBOSet.Get(),
         0, nullptr
      );
   }

   BindBuiltinSamplerSet();
   if (mGeometries[sub.geometrySet]) {
      // Vertex/index buffers available, draw them                      
      //TODO bind any geometry-dependent uniforms here                  
      mGeometries[sub.geometrySet]->Bind();
      mGeometries[sub.geometrySet]->Render();
   }
   else {
      // No geometry available, so simulate a triangle draw             
      // Pipelines usually have a streamless vertex shader bound in     
      // such cases, that draws a zoomed in fullscreen triangle         
      auto cmdbuffer = Mut(mProducer)->GetRenderCB();
      vkCmdDraw(cmdbuffer, 3, 1, 0, 0);
   }
}

/// Reset the used dynamic uniform buffers and the subscribers                
void VulkanPipeline::ResetUniforms() {
   if (mSamplerUBO) {
      // Always keep one sampler set in use, free the rest back to pool 
      mSamplerUBO.Clear();
      mSamplerUBO.InsertDefault(1);
   }

   // Reset dynamic UBO's usage, keep the allocated space and values    
   for (auto ubo : mRelevantDynamicDescriptors)
      ubo->mUsedCount = 0;

   // Subscribers should be always at least one                         
   mSubscribers.Clear();
   mSubscribers.InsertDefault(1);

   // Same applies to geometry sets                                     
   mGeometries.clear();
   // LOCAL (not upstream): plain vector - see VulkanPipeline.hpp        
   mGeometries.push_back(nullptr);
}
