/// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Test-only observation of the first content draw, excluding stencil draws.
struct VulkanDrawProbe {
   virtual void MeasureNextDraw() = 0;
   virtual bool HadVisibleSamples() const = 0;
protected:
   ~VulkanDrawProbe() = default;
};
