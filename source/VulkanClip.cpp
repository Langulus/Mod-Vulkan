/// SPDX-License-Identifier: GPL-3.0-or-later
#include "Vulkan.hpp"
#include <Langulus/Math/Tags.hpp>
#include <Langulus/CppAPI/Physical.hpp>
#include <cmath>

VulkanClip::VulkanClip(VulkanLayer const* layer, Neat const& desc)
   : Downcastable {this}, ProducedFrom {layer, desc} {
   Range2 rect = mRect;
   if (!desc.ExtractData(rect)) {
      const auto readPair = [](Tag const& tag) -> Vec2 {
         LglsAssert((tag.GetCount() == 1 or tag.GetCount() == 2) and tag.Is<Real>(),
                    "Expected one or two local clip coordinates");
         return {tag.AsAt<Real>(0), tag.AsAt<Real>(tag.GetCount() - 1)};
      };
      if (auto size = desc.GetTag<Tags::Size>()) {
         Vec2 origin {};
         if (auto place = desc.GetTag<Tags::Place>()) origin = readPair(*place);
         rect = Range2 {origin, origin + readPair(*size)};
      }
   }
   auto mode = mMode;
   desc.ExtractData(mode);
   if (auto texts = desc.GetData<Text>(); texts and texts->GetCount()) {
      const auto& token = (*texts)[0].As<Text>();
      LglsAssert(token == "inside" or token == "outside", "Clip mode must be inside or outside");
      mode = token == "inside" ? Things::ClipMode::KeepInside : Things::ClipMode::KeepOutside;
   }
   Configure(rect, mode);
   Couple(desc);
}

void VulkanClip::Configure(Range2 const& rect, Things::ClipMode mode) {
   LglsAssert(mode == Things::ClipMode::KeepInside or mode == Things::ClipMode::KeepOutside, "Invalid clip mode");
   for (size_t i = 0; i != 2; ++i) {
      LglsAssert(std::isfinite(rect.mMin[i]) and std::isfinite(rect.mMax[i])
         and rect.mMin[i] <= rect.mMax[i], "Invalid clip bounds");
   }
   mRect = rect;
   mMode = mode;
}

ClipStack CollectClips(Things::Thing const& owner, Mat4 const& viewProjection, Level level) {
   ClipStack clips;
   for (auto node = *owner.GetOwner(); node; node = *node->GetOwner()) {
      for (auto part : node->GetParts()) {
         const auto clip = dynamic_cast<const Things::Clip*>(part);
         if (!clip) continue;
         const auto instance = node->SeekPart<Things::Instance, Seek::HereAndAbove>();
         const auto transform = instance ? viewProjection * instance->GetModelTransform(level) : viewProjection;
         const auto rect = clip->GetRectangle();
         ProjectedClip quad {{}, clip->GetMode()};
         for (unsigned i = 0; i != 4; ++i) {
            const auto x = (i & 1) ? rect.mMax[0] : rect.mMin[0];
            const auto y = (i & 2) ? rect.mMax[1] : rect.mMin[1];
            quad.corners[i] = Vec4f {transform * Vec4 {x, y, 0, 1}};
         }
         clips.push_back(quad);
      }
   }
   return clips;
}
