file(GLOB_RECURSE
   LANGULUS_MOD_VULKAN_TEST_SOURCES 
   LIST_DIRECTORIES FALSE CONFIGURE_DEPENDS
   *.cpp
)

add_langulus_test(LangulusModVulkanTest
   SOURCES        ${LANGULUS_MOD_VULKAN_TEST_SOURCES}
   LIBRARIES      Langulus
   DEPENDENCIES   LangulusModVulkan
                  LangulusModGLFW
                  LangulusModFileSystem
                  LangulusModAssetsImages
                  LangulusModAssetsGeometry
                  LangulusModAssetsMaterials
                  LangulusModPhysics
)

# Make the write and read data dir for PhysFS, because it doesn't have access   
add_custom_command(
    TARGET LangulusModVulkanTest POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
      "$<TARGET_FILE_DIR:LangulusModVulkanTest>/data/assets/images"
    COMMAND ${CMAKE_COMMAND} -E copy
      "${CMAKE_CURRENT_SOURCE_DIR}/polygons.png"
      "$<TARGET_FILE_DIR:LangulusModVulkanTest>/data/assets/images/polygons.png"
)