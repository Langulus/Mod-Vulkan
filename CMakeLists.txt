cmake_minimum_required(VERSION 3.30)
project(LangulusModVulkan
    VERSION         1.0.0
    DESCRIPTION     "Langulus plug-in module for rendering real-time graphics using the Vulkan API"
    HOMEPAGE_URL    https://langulus.com
)

# Retrieve Vulkan installation, requires CMake 3.24+                            
find_package(Vulkan REQUIRED COMPONENTS shaderc_combined glslc)

file(GLOB_RECURSE
	LANGULUS_MOD_VULKAN_SOURCES 
	LIST_DIRECTORIES FALSE CONFIGURE_DEPENDS
	source/*.cpp
)

# Build the module                                                              
set(clip_shader "${CMAKE_CURRENT_BINARY_DIR}/ClipMask.spv.inc")
add_custom_command(OUTPUT "${clip_shader}"
    COMMAND Vulkan::glslc -mfmt=c "${CMAKE_CURRENT_SOURCE_DIR}/source/inner/ClipMask.vert" -o "${clip_shader}"
    DEPENDS source/inner/ClipMask.vert VERBATIM)
add_library(LangulusModVulkan SHARED ${LANGULUS_MOD_VULKAN_SOURCES} "${clip_shader}")

target_link_libraries(LangulusModVulkan
    PRIVATE     Langulus
                Vulkan::Vulkan
                Vulkan::shaderc_combined
)

target_include_directories (LangulusModVulkan
    PRIVATE     ${Vulkan_INCLUDE_DIRS} "${CMAKE_CURRENT_BINARY_DIR}"
)

if(LANGULUS_OPTION_TESTING)
    enable_testing()
	add_subdirectory(test)
endif()