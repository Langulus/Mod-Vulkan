///
/// LOCAL (not upstream) - Langulus::Module::Vulkan port to wip
///
#pragma once
#include <Langulus/Thing.hpp>
#include <Langulus/Verbs/Create.hpp>

/// Part::RunIn and Thing::DoIn are commented out on wip, so dispatch only to
/// the direct owners. The seek direction is ignored until upstream restores
/// hierarchical execution. Same stub as in Mod-GLFW.
/// Create verbs go straight to Thing::Create: Thing::Do executes the verb's
/// *argument* as a flow, so a recipe came back unchanged as "done" output and
/// nothing was produced (e.g. the pipeline's Material never got created).
template<Langulus::Seek, Langulus::CT::Executable V>
V& Langulus::Things::Part::RunIn(V& verb) {
   for (auto& owner : mOwners) {
      V local = verb;
      if constexpr (Langulus::Same<V, Langulus::Verbs::Create>)
         const_cast<Thing*>(*owner)->Create(local);
      else
         const_cast<Thing*>(*owner)->Do(local);
      if (local.IsDone())
         verb << Abandon(local.GetOutput());
   }
   return verb;
}
