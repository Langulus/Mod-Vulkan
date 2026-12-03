set(vulkan_test_modules LangulusModVulkan LangulusModGLFW LangulusModFileSystem
   LangulusModAssetsImages LangulusModAssetsGeometry LangulusModAssetsMaterials LangulusModPhysics)
add_langulus_test(LangulusModVulkanTest
   SOURCES TestRenderer.cpp
   LIBRARIES Langulus
   DEPENDENCIES ${vulkan_test_modules}
)
add_langulus_test(LangulusModVulkanClipTest
   SOURCES TestClip.cpp
   LIBRARIES Langulus
   DEPENDENCIES ${vulkan_test_modules}
)

# Make the write and read data dir for PhysFS, because it doesn't have access   
add_custom_command(
    TARGET LangulusModVulkanClipTest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
      "$<TARGET_FILE_DIR:LangulusModVulkanClipTest>/data/assets/images"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/polygons.png"
      "$<TARGET_FILE_DIR:LangulusModVulkanClipTest>/data/assets/images/polygons.png"
)