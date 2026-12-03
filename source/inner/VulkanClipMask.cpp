/// SPDX-License-Identifier: GPL-3.0-or-later
#include "VulkanClipMask.hpp"

void VulkanClipMask::Destroy(VkDevice device) {
   vkDestroyPipeline(device, std::exchange(pipeline, VK_NULL_HANDLE), nullptr);
   vkDestroyPipelineLayout(device, std::exchange(layout, VK_NULL_HANDLE), nullptr);
}

void VulkanClipMask::Initialize(VkDevice device, VkRenderPass pass) {
   static constexpr uint32_t code[] =
      #include "ClipMask.spv.inc"
   ;
   static_assert(sizeof(ProjectedClip::Corners) == 16 * sizeof(float));
   VkPushConstantRange range {VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(ProjectedClip::Corners)};
   VkPipelineLayoutCreateInfo li {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
   li.pushConstantRangeCount = 1;
   li.pPushConstantRanges = &range;
   LglsAssert(vkCreatePipelineLayout(device, &li, nullptr, &layout) == VK_SUCCESS, "Cannot create clip layout");
   VkShaderModuleCreateInfo si {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
   si.codeSize = sizeof(code);
   si.pCode = code;
   VkShaderModule shader {};
   if (vkCreateShaderModule(device, &si, nullptr, &shader) != VK_SUCCESS) {
      Destroy(device);
      LglsError("Cannot create clip mask shader");
   }
   VkPipelineShaderStageCreateInfo stage {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
   stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
   stage.module = shader;
   stage.pName = "main";
   VkPipelineVertexInputStateCreateInfo input {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
   VkPipelineInputAssemblyStateCreateInfo assembly {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
   assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
   VkPipelineRasterizationStateCreateInfo raster {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
   raster.lineWidth = 1;
   VkPipelineViewportStateCreateInfo viewport {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
   viewport.viewportCount = viewport.scissorCount = 1;
   VkPipelineMultisampleStateCreateInfo samples {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
   samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
   VkPipelineColorBlendAttachmentState noColor {};
   VkPipelineColorBlendStateCreateInfo blend {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
   blend.attachmentCount = 1;
   blend.pAttachments = &noColor;
   VkPipelineDepthStencilStateCreateInfo stencil {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
   stencil.stencilTestEnable = VK_TRUE;
   stencil.front.compareOp = VK_COMPARE_OP_EQUAL;
   stencil.front.passOp = VK_STENCIL_OP_REPLACE;
   stencil.back = stencil.front;
   const VkDynamicState states[] {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
      VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK, VK_DYNAMIC_STATE_STENCIL_WRITE_MASK, VK_DYNAMIC_STATE_STENCIL_REFERENCE};
   VkPipelineDynamicStateCreateInfo dynamic {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
   dynamic.dynamicStateCount = std::size(states);
   dynamic.pDynamicStates = states;
   VkGraphicsPipelineCreateInfo ci {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
   ci.stageCount = 1;
   ci.pStages = &stage;
   ci.pVertexInputState = &input;
   ci.pInputAssemblyState = &assembly;
   ci.pViewportState = &viewport;
   ci.pRasterizationState = &raster;
   ci.pMultisampleState = &samples;
   ci.pDepthStencilState = &stencil;
   ci.pColorBlendState = &blend;
   ci.pDynamicState = &dynamic;
   ci.layout = layout;
   ci.renderPass = pass;
   const auto result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline);
   vkDestroyShaderModule(device, shader, nullptr);
   if (result != VK_SUCCESS) {
      Destroy(device);
      LglsError("Cannot create clip mask pipeline");
   }
}

void VulkanClipMask::Record(VkDevice device, VkRenderPass pass, VkCommandBuffer cb, VkRect2D area, ClipStack const& clips) {
   if (!pipeline) Initialize(device, pass);
   VkClearAttachment clear {};
   clear.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
   VkClearRect bounds {area, 0, 1};
   vkCmdClearAttachments(cb, 1, &clear, 1, &bounds);
   vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
   const auto draw = [&](ProjectedClip::Corners const& quad, uint32_t compare, uint32_t write, uint32_t ref) {
      vkCmdSetStencilCompareMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, compare);
      vkCmdSetStencilWriteMask(cb, VK_STENCIL_FACE_FRONT_AND_BACK, write);
      vkCmdSetStencilReference(cb, VK_STENCIL_FACE_FRONT_AND_BACK, ref);
      vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(quad), quad.data());
      vkCmdDraw(cb, 4, 1, 0, 0);
   };
   static const ProjectedClip::Corners screen {
      Vec4f {-1,-1,0,1}, Vec4f {1,-1,0,1}, Vec4f {-1,1,0,1}, Vec4f {1,1,0,1}
   };
   // Bit 0 accumulates rejections. Bit 1 is temporary, so nesting is not
   // limited by the number of stencil bits. Neither depth nor color is written.
   for (const auto& clip : clips) {
      if (clip.mode == Things::ClipMode::KeepOutside)
         draw(clip.corners, 0, 1, 1);
      else {
         draw(screen, 0, 2, 2);
         draw(clip.corners, 0, 2, 0);
         draw(screen, 2, 1, 3);
      }
   }
}
