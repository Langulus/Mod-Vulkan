/// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../VulkanClip.hpp"

struct VulkanClipMask {
   void Record(VkDevice, VkRenderPass, VkCommandBuffer, VkRect2D, ClipStack const&);
   void Destroy(VkDevice);
private:
   void Initialize(VkDevice, VkRenderPass);
   VkPipelineLayout layout {};
   VkPipeline pipeline {};
};
