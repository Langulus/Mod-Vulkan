/// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Export.hpp"
#include <Langulus/CppAPI/Clip.hpp>
#include <array>

struct VulkanClip final : Things::Clip, ProducedFrom<VulkanLayer> {
   using CTTI_Bases = Things::Clip;
   using CTTI_Producer = VulkanLayer;
   using CTTI_Abstract = No;
   VulkanClip(VulkanLayer const*, Neat const&);
   void Configure(Range2 const&, Things::ClipMode) override;
   Range2 GetRectangle() const noexcept override { return mRect; }
   Things::ClipMode GetMode() const noexcept override { return mMode; }
   void Teardown() override {
      ProducedFrom<VulkanLayer>::Teardown();
      Things::Clip::Teardown();
   }
private:
   Range2 mRect {Vec2 {-0.5}, Vec2 {0.5}};
   Things::ClipMode mMode = Things::ClipMode::KeepInside;
};

struct ProjectedClip {
   using Corners = std::array<Vec4f, 4>;
   Corners corners;
   Things::ClipMode mode;
};
using ClipStack = std::vector<ProjectedClip>;
ClipStack CollectClips(Things::Thing const&, Mat4 const& viewProjection, Level);
