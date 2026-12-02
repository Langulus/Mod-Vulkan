///
/// LOCAL (not upstream) - Langulus::Module::Vulkan port to wip
///
#pragma once
#include <Langulus/Neat.hpp>

/// LOCAL (not upstream): Neat::ForEach looks a bucket up by the lambda's exact
/// dense type, but content arrives as abstract pointers (`Things::Mesh*` from
/// a Ref, `VulkanLayer const*`), so `[](Things::Mesh const&)` never matched
/// ("Couldn't generate material request for pipeline"). Find it by type.
template<class T>
inline T const* FindContent(Neat const& descriptor) {
   T const* result = nullptr;
   auto scan = [&](Many const& block) {
      if (result or not block.IsSparse() or not block.GetCount())
         return;
      if (block.template IsExact<T*>() or block.template IsExact<T const*>())
         result = *reinterpret_cast<T* const*>(block.GetRaw());
   };
   descriptor.ForEachData([&](Many const& bucket) {
      if (bucket.IsDeep())
         bucket.ForEach([&](Many const& inner) { scan(inner); });
      else
         scan(bucket);
      return result ? Loop::Break : Loop::Continue;
   });
   return result;
}
