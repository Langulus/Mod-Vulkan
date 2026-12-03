# Mod-Vulkan
Langulus plug-in module for rendering using Vulkan

Without a camera, `VulkanLayer(size(width, height))` fits the logical
coordinate space into the window with centered letterboxing. Omit `size`
to continue using physical window pixels. A `hidden(1)` tag on a Thing
excludes it and its descendants from drawing without removing parts or
changing their transforms. For example, `#overlay ~ hidden(1)` shows it again.

## Clipping a subtree

Create a `Things::Clip` on an ancestor of the renderables to mask:

```text
create VulkanClip(size(80), `outside`)
```

This cuts an 80-by-80 hole. Use `inside` to keep the interior instead (the
default). `place(x, y)` gives the local minimum corner (default: `0, 0`),
and `size(width, height)` gives the extent; a single size means a square.
Without a size, the rectangle is a unit square centered on the origin.

The mask uses the first physical instance on the clip's Thing, or the nearest
ancestor with an instance, and the active camera; without an instance its
transform is identity. Changes to the transform or to `Clip::Configure` take
effect on the next frame. Clips apply to descendants, not to the owner itself
or siblings. Nested clips all apply, regardless of draw order.

### Running the animated clip test

Select `LangulusModVulkanClipTest` as the build/run target, or use:

```powershell
cmake --build out\build\windows-clang-x64-debug-safe-AVX2 --target LangulusModVulkanClipTest
ctest --test-dir out\build\windows-clang-x64-debug-safe-AVX2 -R '^LangulusModVulkanClipTest$' --output-on-failure
```

The [test scene](test/TestClip.cpp) is one Flow `Thing(...)` descriptor. Its
`input` blocks bind the enclosed movement verbs to that Thing's instance.
`SlideRight` is a unit X force: `move@0.25*160 SlideRight` changes velocity
at 0.25 seconds, and `move@1.25*-320 SlideRight` reverses it one second later.
Physics advances both the sprite and the mask in 25 ms steps; no frame sets a
position directly. The second loop replays the timeline with the opposite clip
mode. GPU sample queries check visibility without taking screenshots.
