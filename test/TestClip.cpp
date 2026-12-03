/// SPDX-License-Identifier: GPL-3.0-or-later
#include "DrawProbe.hpp"
#include <Langulus/Testing.hpp>
#include <Langulus/CppAPI/Clip.hpp>
#include <Langulus/CppAPI/Image.hpp>
#include <Langulus/CppAPI/Physical.hpp>
#include <Langulus/Framerate.hpp>
#include <Langulus/Primitives/TBox.hpp>
#include <Langulus/Vectors/TForce.hpp>
#include <Langulus/Verbs/Move.hpp>

using namespace Langulus;

namespace {
   constexpr auto Scene = R"FLOW(
      Thing(
         GLFW::Window(size(320, 320)),
         VulkanRenderer(),
         VulkanLayer(),
         Euclidean::World(),
         Thing(
            name(`Window mask`),
            VulkanClip(size(80), `outside`),
            Euclidean::Instance(place(100, 100), size(1)),
            input(
               { move@2.5*-160 SlideRight }
               { move@3*320 SlideRight }
               { move@3.5*-160 SlideRight }
            ),
            Thing(
               name(`Inner mask`),
               VulkanClip(size(0), `outside`),
               Thing(
                  name(`Sprite`),
                  VulkanRenderable(),
                  Mesh(Box2()),
                  Image(`polygons.png`),
                  Euclidean::Instance(place(60, 140), size(32)),
                  input(
                     { move@0.25*160 SlideRight }
                     { move@1.25*-320 SlideRight }
                     { move@2.25*160 SlideRight }
                  )
               )
            )
         ),
         Thing(name(`Sibling`), VulkanClip(size(320), `outside`))
      )
   )FLOW";

   // Preserve the descriptor's declaration order: e.g. a window must exist
   // before its renderer. Timed input belongs to the local physical instance.
   void Populate(Things::Thing& owner, Many const& members) {
      if (members.IsDeep()) {
         members.ForEach([&](Many const& group) { Populate(owner, group); });
         return;
      }
      const auto count = members.ForEach(
         [&](Recipe const& recipe) {
            if (recipe.GetTarget() == MetaDataOf<Things::Thing>()) {
               auto child = owner.CreateChild();
               Populate(**child, recipe.GetDescriptor());
            }
            else {
               INFO("Creating " << std::string(recipe.GetTarget().GetName()));
               auto part = owner.CreatePartToken(recipe.GetTarget().GetName(), Absorb, recipe.GetDescriptor());
               REQUIRE(part.GetCount() == 1);
            }
         },
         [&](Tag const& tag) {
            if (!tag.IsTag<Tags::Input>()) {
               owner.AddTag(tag);
               return;
            }
            auto* instance = dynamic_cast<Things::Instance*>(owner.GetPartMeta(MetaDataOf<Things::Instance>()));
            REQUIRE(instance);
            const auto keys = tag.ForEach([&](Flow::Code const& code) {
               auto parsed = code.Parse(false);
               REQUIRE(parsed.GetCount() == 1);
               auto& command = parsed.As<Verb>();
               REQUIRE(command.IsVerb<Verbs::Move>());
               REQUIRE(command.GetTime() > 0);
               owner.GetFlow()->Push(command.In(instance));
            });
            REQUIRE(keys > 0);
         }
      );
      REQUIRE(count == members.GetCount());
   }
}

TEST_CASE("A textured rectangle slides through a local clip on timed forces") {
   auto root = Things::Thing::Root();
   REQUIRE(RTTI::Registry::GetMetaDataByToken("Langulus::Things::Clip") != nullptr);
   for (auto name : {"GLFW", "Vulkan", "FileSystem", "AssetsImages", "AssetsGeometry", "AssetsMaterials", "Physics"})
      root.LoadMod(name);
   (void) MetaDataOf<Math::Box2>();
   using Right = NamedValue<Math::Force3 {Math::Vec3 {1, 0, 0}}, "SlideRight">;
   (void) RTTI::DefinitionConst::Reflect<Math::Force3, Right>();

   const auto scene = Flow::Code {Scene}.Parse();
   REQUIRE(scene.GetCount() == 1);
   const auto& layout = scene.As<Recipe>();
   REQUIRE(layout.GetTarget() == MetaDataOf<Things::Thing>());
   Populate(root, layout.GetDescriptor());
   auto* mask = root.GetNamedChild("Window mask");
   REQUIRE(mask);
   auto* inner = mask->GetNamedChild("Inner mask");
   REQUIRE(inner);
   auto* sprite = inner->GetNamedChild("Sprite");
   REQUIRE(sprite);
   REQUIRE(root.GetNamedChild("Sibling"));
   const auto* texture = dynamic_cast<Things::Image*>(sprite->GetPartMeta(MetaDataOf<Things::Image>()));
   REQUIRE(texture);
   REQUIRE(texture->GetView().mWidth > 1);
   const auto* body = dynamic_cast<Things::Instance*>(sprite->GetPartMeta(MetaDataOf<Things::Instance>()));
   auto* probe = dynamic_cast<VulkanDrawProbe*>(root.GetPartMeta(MetaDataOf<Things::Renderer>()));
   auto* clip = dynamic_cast<Things::Clip*>(mask->GetPartMeta(MetaDataOf<Things::Clip>()));
   auto* hole = dynamic_cast<Things::Clip*>(inner->GetPartMeta(MetaDataOf<Things::Clip>()));
   const auto* maskBody = dynamic_cast<Things::Instance*>(mask->GetPartMeta(MetaDataOf<Things::Instance>()));
   REQUIRE(body);
   REQUIRE(probe);
   REQUIRE(clip);
   REQUIRE(hole);
   REQUIRE(maskBody);

   // Warm up the graphics pipeline before pacing the visible animation.
   REQUIRE(root.Update({}));
   Framerate<40> presentation;
   constexpr auto step = 1000ms / presentation.FramesPerSecond;
   // Hold, accelerate right, reverse, brake, repeat. Physics always receives
   // the same timestep, independent of presentation speed.
   for (int lap = 0; lap != 2; ++lap) {
      if (lap) root.GetFlow()->Reset();
      const auto mode = lap ? Things::ClipMode::KeepInside : Things::ClipMode::KeepOutside;
      clip->Configure(clip->GetRectangle(), mode);
      Real previousX = body->GetModelTransform().GetPosition()[0];
      for (int frame = 1; frame <= 144; ++frame) {
         CAPTURE(lap);
         CAPTURE(frame);
         probe->MeasureNextDraw();
         REQUIRE(root.Update(step));
         const auto x = body->GetModelTransform().GetPosition()[0];
         const bool visible = probe->HadVisibleSamples();
         if (frame == 5 || frame >= 92) REQUIRE(x == doctest::Approx(60));
         if (frame == 30 || frame == 70) {
            REQUIRE(x - previousX == doctest::Approx(frame == 30 ? 4 : -4));
            REQUIRE(x > 124);
            REQUIRE(x < 160);
            REQUIRE(visible == (mode == Things::ClipMode::KeepInside));
         }
         if (frame == 49) {
            REQUIRE(x > 200);
            REQUIRE(visible == (mode == Things::ClipMode::KeepOutside));
         }
         if (frame == 120) {
            REQUIRE(maskBody->GetModelTransform().GetPosition()[0] < 30);
            REQUIRE(visible == (mode == Things::ClipMode::KeepInside));
         }
         previousX = x;
         presentation.Tick();
      }
      REQUIRE(maskBody->GetModelTransform().GetPosition()[0] == doctest::Approx(100));
   }

   // The stopped sprite is outside the outer window; move the window over
   // it, then use an inner hole to exclude it without moving the sprite.
   clip->Configure(Math::Range2 {Math::Vec2 {-80, 0}, Math::Vec2 {0, 80}}, Things::ClipMode::KeepInside);
   for (const bool cut : {false, true}) {
      if (cut)
         hole->Configure(clip->GetRectangle(), Things::ClipMode::KeepOutside);
      probe->MeasureNextDraw();
      REQUIRE(root.Update(step));
      REQUIRE(probe->HadVisibleSamples() == !cut);
   }
}
