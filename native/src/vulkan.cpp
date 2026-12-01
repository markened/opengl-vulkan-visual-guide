#define GLFW_INCLUDE_VULKAN
#include "common.hpp"
#include "scene.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(VkResult result, const char* action) {
    if (result != VK_SUCCESS) throw std::runtime_error(std::string(action) + " failed (VkResult " + std::to_string(result) + ")");
}
struct QueueFamilies {
    std::optional<uint32_t> graphics, present;
    bool complete() const { return graphics.has_value() && present.has_value(); }
};
struct SwapSupport {
    VkSurfaceCapabilitiesKHR capabilities{};
    std::vector<VkSurfaceFormatKHR> formats;
    std::vector<VkPresentModeKHR> modes;
};

// Vulkan objects have explicit lifetimes. This class owns long-lived objects
// and tears them down when the app exits or setup throws an exception.
class VulkanApp {
public:
    explicit VulkanApp(SceneState state) : state_(std::move(state)) {}
    ~VulkanApp() { cleanup(); }
    void run() {
        // Dependency order: a surface needs an instance, a swapchain needs a
        // device and surface, and framebuffers need the render pass and views.
        createWindow(); createInstance(); createSurface(); chooseDevice(); createDevice();
        createSwapchainObjects(); createGeometry(); createCommands(); createSync();
        std::cout << "Vulkan controls: 1=2D, 2=3D, Space=pause, Esc=exit\n";
        while (!glfwWindowShouldClose(window_)) {
            glfwPollEvents();
            drawFrame();
        }
        check(vkDeviceWaitIdle(device_), "Wait for device idle");
    }

private:
    // Two CPU frames can be prepared while the GPU is still working on one.
    static constexpr size_t maxFramesInFlight = 2;
    SceneState state_;
    GLFWwindow* window_ = nullptr;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE, presentQueue_ = VK_NULL_HANDLE;
    QueueFamilies families_{};
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    std::vector<VkImage> swapImages_;
    std::vector<VkImageView> swapViews_;
    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED, depthFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{};
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    struct DepthResource { VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    std::vector<DepthResource> depths_;
    std::vector<VkFramebuffer> framebuffers_;
    VkBuffer vertexBuffer_ = VK_NULL_HANDLE, indexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory vertexMemory_ = VK_NULL_HANDLE, indexMemory_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::array<VkCommandBuffer,maxFramesInFlight> commands_{};
    std::array<VkSemaphore,maxFramesInFlight> imageAvailable_{};
    // A present semaphore belongs to a swapchain image: presentation may still
    // be waiting on it after the CPU frame's fence has signaled.
    std::vector<VkSemaphore> renderFinishedPerImage_;
    std::array<VkFence,maxFramesInFlight> inFlight_{};
    size_t currentFrame_ = 0;

    void createWindow() {
        // GLFW creates only a platform window here; Vulkan owns the rendering.
        if (!glfwVulkanSupported()) throw std::runtime_error("GLFW cannot find a Vulkan loader");
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
        window_ = glfwCreateWindow(900,700,"Vulkan",nullptr,nullptr);
        if (!window_) throw std::runtime_error("Could not create a Vulkan window");
        state_.lastTime = glfwGetTime();
        glfwSetWindowUserPointer(window_, &state_);
        glfwSetKeyCallback(window_, keyCallback);
        glfwSetFramebufferSizeCallback(window_, resizeCallback);
        updateTitle(window_, state_);
    }
    void createInstance() {
        uint32_t extensionCount = 0;
        // GLFW lists the instance extensions required by this window system.
        const char** extensions = glfwGetRequiredInstanceExtensions(&extensionCount);
        if (!extensions || extensionCount == 0) throw std::runtime_error("GLFW supplied no Vulkan surface extensions");
        std::vector<const char*> enabled(extensions,extensions+extensionCount);
        uint32_t availableCount=0;
        check(vkEnumerateInstanceExtensionProperties(nullptr,&availableCount,nullptr),"Count instance extensions");
        std::vector<VkExtensionProperties> available(availableCount);
        check(vkEnumerateInstanceExtensionProperties(nullptr,&availableCount,available.data()),"Read instance extensions");
        // Portability enumeration exposes implementations such as MoltenVK when available.
        const bool portability=std::any_of(available.begin(),available.end(),[](const auto& p) {
            return std::strcmp(p.extensionName,VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)==0;
        });
        if (portability) enabled.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "OpenGL Vulkan Native Compare";
        app.applicationVersion = VK_MAKE_VERSION(1,0,0);
        app.pEngineName = "None";
        app.apiVersion = VK_API_VERSION_1_0;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = static_cast<uint32_t>(enabled.size());
        info.ppEnabledExtensionNames = enabled.data();
        if (portability) info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        check(vkCreateInstance(&info,nullptr,&instance_),"Create Vulkan instance");
    }
    void createSurface() { check(glfwCreateWindowSurface(instance_,window_,nullptr,&surface_),"Create window surface"); }
    QueueFamilies queueFamilies(VkPhysicalDevice device) const {
        QueueFamilies result;
        // A graphics queue executes recorded work; a present queue displays images.
        // Some devices provide both capabilities in one family, others do not.
        uint32_t count=0;vkGetPhysicalDeviceQueueFamilyProperties(device,&count,nullptr);
        std::vector<VkQueueFamilyProperties> props(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device,&count,props.data());
        for (uint32_t i=0;i<count;++i) {
            if (props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) result.graphics=i;
            VkBool32 supportsPresent=VK_FALSE;
            check(vkGetPhysicalDeviceSurfaceSupportKHR(device,i,surface_,&supportsPresent),"Query present support");
            if (supportsPresent) result.present=i;
            if (result.complete()) break;
        }
        return result;
    }
    SwapSupport swapSupport(VkPhysicalDevice device) const {
        SwapSupport result;
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device,surface_,&result.capabilities),"Query surface capabilities");
        uint32_t count=0;
        check(vkGetPhysicalDeviceSurfaceFormatsKHR(device,surface_,&count,nullptr),"Query surface formats");
        result.formats.resize(count);
        if (count) check(vkGetPhysicalDeviceSurfaceFormatsKHR(device,surface_,&count,result.formats.data()),"Read surface formats");
        check(vkGetPhysicalDeviceSurfacePresentModesKHR(device,surface_,&count,nullptr),"Query present modes");
        result.modes.resize(count);
        if (count) check(vkGetPhysicalDeviceSurfacePresentModesKHR(device,surface_,&count,result.modes.data()),"Read present modes");
        return result;
    }
    bool hasSwapchainExtension(VkPhysicalDevice device) const {
        uint32_t count=0;
        check(vkEnumerateDeviceExtensionProperties(device,nullptr,&count,nullptr),"Enumerate device extensions");
        std::vector<VkExtensionProperties> props(count);
        check(vkEnumerateDeviceExtensionProperties(device,nullptr,&count,props.data()),"Read device extensions");
        return std::any_of(props.begin(),props.end(),[](const auto& p){return std::strcmp(p.extensionName,VK_KHR_SWAPCHAIN_EXTENSION_NAME)==0;});
    }
    void chooseDevice() {
        uint32_t count=0;check(vkEnumeratePhysicalDevices(instance_,&count,nullptr),"Enumerate GPUs");
        if (!count) throw std::runtime_error("No Vulkan device found");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance_,&count,devices.data()),"Read GPUs");
        for (auto device: devices) {
            // The demo needs a device that can both draw and present to this surface.
            const auto families=queueFamilies(device);
            if (!families.complete() || !hasSwapchainExtension(device)) continue;
            const auto support=swapSupport(device);
            if (support.formats.empty() || support.modes.empty()) continue;
            physical_=device;families_=families;break;
        }
        if (!physical_) throw std::runtime_error("No GPU supports Vulkan graphics and presentation here");
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical_,&props);
        std::cout << "Vulkan device: " << props.deviceName << '\n';
    }
    void createDevice() {
        // Request one queue from each distinct family and enable swapchain support.
        const std::set<uint32_t> unique={*families_.graphics,*families_.present};
        std::vector<VkDeviceQueueCreateInfo> queues;
        const float priority=1.0f;
        for (uint32_t family: unique) {
            VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
            queue.queueFamilyIndex=family;queue.queueCount=1;queue.pQueuePriorities=&priority;queues.push_back(queue);
        }
        std::vector<const char*> extensions={VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        uint32_t extensionCount=0;
        check(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,nullptr),"Count device extensions");
        std::vector<VkExtensionProperties> available(extensionCount);
        check(vkEnumerateDeviceExtensionProperties(physical_,nullptr,&extensionCount,available.data()),"Read device extensions");
        // A portability device advertises this subset extension and requires it.
        if (std::any_of(available.begin(),available.end(),[](const auto& p) {
            return std::strcmp(p.extensionName,"VK_KHR_portability_subset")==0;
        })) extensions.push_back("VK_KHR_portability_subset");
        VkPhysicalDeviceFeatures features{};
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        info.queueCreateInfoCount=static_cast<uint32_t>(queues.size());info.pQueueCreateInfos=queues.data();
        info.enabledExtensionCount=static_cast<uint32_t>(extensions.size());info.ppEnabledExtensionNames=extensions.data();info.pEnabledFeatures=&features;
        check(vkCreateDevice(physical_,&info,nullptr,&device_),"Create logical device");
        vkGetDeviceQueue(device_,*families_.graphics,0,&graphicsQueue_);
        vkGetDeviceQueue(device_,*families_.present,0,&presentQueue_);
    }
    VkFormat chooseDepthFormat() const {
        for (VkFormat format: {VK_FORMAT_D32_SFLOAT,VK_FORMAT_D24_UNORM_S8_UINT}) {
            VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(physical_,format,&props);
            if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return format;
        }
        throw std::runtime_error("No supported depth format");
    }
    uint32_t memoryType(uint32_t supported,VkMemoryPropertyFlags required) const {
        // Vulkan exposes memory types. An allocation must satisfy both the
        // resource's supported-type mask and the requested access properties.
        VkPhysicalDeviceMemoryProperties memory{};vkGetPhysicalDeviceMemoryProperties(physical_,&memory);
        for (uint32_t i=0;i<memory.memoryTypeCount;++i)
            if ((supported & (1u<<i)) && (memory.memoryTypes[i].propertyFlags & required)==required) return i;
        throw std::runtime_error("No suitable Vulkan memory type");
    }
    void createSwapchainObjects() {
        // These objects depend on the window size or swapchain format and are
        // rebuilt together when a resize makes the old swapchain unusable.
        createSwapchain();createRenderPass();createPipeline();createDepths();createFramebuffers();
        VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (size_t i=0;i<swapImages_.size();++i) {
            VkSemaphore semaphore=VK_NULL_HANDLE;
            check(vkCreateSemaphore(device_,&info,nullptr,&semaphore),"Create present semaphore");
            renderFinishedPerImage_.push_back(semaphore);
        }
    }
    void createSwapchain() {
        const auto support=swapSupport(physical_);
        // Prefer a conventional 8-bit format. FIFO presentation is guaranteed
        // by Vulkan and avoids depending on optional display modes.
        VkSurfaceFormatKHR format=support.formats.front();
        for (const auto& candidate: support.formats)
            if (candidate.format==VK_FORMAT_B8G8R8A8_UNORM && candidate.colorSpace==VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {format=candidate;break;}
        colorFormat_=format.format;depthFormat_=chooseDepthFormat();
        const auto& caps=support.capabilities;
        if (caps.currentExtent.width!=UINT32_MAX) extent_=caps.currentExtent;
        else {
            // Some window systems choose the extent; others let the app clamp it.
            int width=0,height=0;glfwGetFramebufferSize(window_,&width,&height);
            extent_.width=std::clamp(static_cast<uint32_t>(width),caps.minImageExtent.width,caps.maxImageExtent.width);
            extent_.height=std::clamp(static_cast<uint32_t>(height),caps.minImageExtent.height,caps.maxImageExtent.height);
        }
        uint32_t imageCount=caps.minImageCount+1;
        if (caps.maxImageCount && imageCount>caps.maxImageCount) imageCount=caps.maxImageCount;
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface=surface_;info.minImageCount=imageCount;info.imageFormat=colorFormat_;info.imageColorSpace=format.colorSpace;
        info.imageExtent=extent_;info.imageArrayLayers=1;info.imageUsage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        const uint32_t familyIndices[]={*families_.graphics,*families_.present};
        if (familyIndices[0]!=familyIndices[1]) {info.imageSharingMode=VK_SHARING_MODE_CONCURRENT;info.queueFamilyIndexCount=2;info.pQueueFamilyIndices=familyIndices;}
        else info.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform=caps.currentTransform;
        info.compositeAlpha=(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
            ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
            : static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha & -caps.supportedCompositeAlpha);
        info.presentMode=VK_PRESENT_MODE_FIFO_KHR;
        info.clipped=VK_TRUE;
        check(vkCreateSwapchainKHR(device_,&info,nullptr,&swapchain_),"Create swapchain");
        check(vkGetSwapchainImagesKHR(device_,swapchain_,&imageCount,nullptr),"Count swapchain images");
        swapImages_.resize(imageCount);
        check(vkGetSwapchainImagesKHR(device_,swapchain_,&imageCount,swapImages_.data()),"Read swapchain images");
        for (VkImage image: swapImages_) {
            // The swapchain owns images; the app creates a view to use each one
            // as a color attachment in a framebuffer.
            VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image=image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=colorFormat_;
            view.subresourceRange.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT;
            view.subresourceRange.levelCount=1;view.subresourceRange.layerCount=1;
            VkImageView handle=VK_NULL_HANDLE;
            check(vkCreateImageView(device_,&view,nullptr,&handle),"Create swapchain image view");
            swapViews_.push_back(handle);
        }
    }
    void createRenderPass() {
        // The render pass clears color and depth, then leaves color in the
        // layout required by the presentation engine.
        VkAttachmentDescription color{};color.format=colorFormat_;color.samples=VK_SAMPLE_COUNT_1_BIT;
        color.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;color.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;color.finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        VkAttachmentDescription depth{};depth.format=depthFormat_;depth.samples=VK_SAMPLE_COUNT_1_BIT;
        depth.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;depth.storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;depth.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;depth.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        const VkAttachmentDescription attachments[]={color,depth};
        VkAttachmentReference colorRef{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkAttachmentReference depthRef{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};subpass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount=1;subpass.pColorAttachments=&colorRef;subpass.pDepthStencilAttachment=&depthRef;
        VkSubpassDependency dep{};dep.srcSubpass=VK_SUBPASS_EXTERNAL;dep.dstSubpass=0;
        dep.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep.dstStageMask=dep.srcStageMask;
        dep.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo info{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        info.attachmentCount=2;info.pAttachments=attachments;info.subpassCount=1;info.pSubpasses=&subpass;
        info.dependencyCount=1;info.pDependencies=&dep;
        check(vkCreateRenderPass(device_,&info,nullptr,&renderPass_),"Create render pass");
    }
    std::vector<uint32_t> readShader(const std::string& filename) {
        // Vulkan consumes SPIR-V words generated from GLSL by CMake.
        std::ifstream file(filename,std::ios::binary|std::ios::ate);
        if (!file) throw std::runtime_error("Cannot open shader: " + filename);
        const auto size=file.tellg();
        if (size<=0 || size%4!=0) throw std::runtime_error("Invalid SPIR-V shader: " + filename);
        std::vector<uint32_t> words(static_cast<size_t>(size)/4);
        file.seekg(0);file.read(reinterpret_cast<char*>(words.data()),size);
        if (!file) throw std::runtime_error("Cannot read shader: " + filename);
        return words;
    }
    VkShaderModule shaderModule(const std::vector<uint32_t>& words) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize=words.size()*sizeof(uint32_t);info.pCode=words.data();
        VkShaderModule module=VK_NULL_HANDLE;
        check(vkCreateShaderModule(device_,&info,nullptr,&module),"Create shader module");
        return module;
    }
    void createPipeline() {
        // Most graphics state is fixed when the Vulkan pipeline is created.
        // Viewport and scissor remain dynamic so commands can use the current size.
        const auto vsWords=readShader(std::string(NATIVE_SHADER_DIR)+"/scene.vert.spv");
        const auto fsWords=readShader(std::string(NATIVE_SHADER_DIR)+"/scene.frag.spv");
        const VkShaderModule vs=shaderModule(vsWords),fs=shaderModule(fsWords);
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vs;stages[0].pName="main";
        stages[1].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fs;stages[1].pName="main";
        VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription attrs[2]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,pos)},
                                                    {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,color)}};
        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertexInput.vertexBindingDescriptionCount=1;vertexInput.pVertexBindingDescriptions=&binding;
        vertexInput.vertexAttributeDescriptionCount=2;vertexInput.pVertexAttributeDescriptions=attrs;
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount=1;viewport.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode=VK_POLYGON_MODE_FILL;raster.cullMode=VK_CULL_MODE_NONE;
        raster.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;raster.lineWidth=1.0f;
        VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisample.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable=VK_TRUE;depth.depthWriteEnable=VK_TRUE;depth.depthCompareOp=VK_COMPARE_OP_LESS;
        VkPipelineColorBlendAttachmentState blendAttachment{};
        blendAttachment.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT|VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        blend.attachmentCount=1;blend.pAttachments=&blendAttachment;
        const VkDynamicState dynamics[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount=2;dynamic.pDynamicStates=dynamics;
        VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Mat4)};
        // Push constants send the MVP matrix without a descriptor set or buffer.
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.pushConstantRangeCount=1;layout.pPushConstantRanges=&push;
        check(vkCreatePipelineLayout(device_,&layout,nullptr,&pipelineLayout_),"Create pipeline layout");
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount=2;info.pStages=stages;info.pVertexInputState=&vertexInput;info.pInputAssemblyState=&assembly;
        info.pViewportState=&viewport;info.pRasterizationState=&raster;info.pMultisampleState=&multisample;
        info.pDepthStencilState=&depth;info.pColorBlendState=&blend;info.pDynamicState=&dynamic;
        info.layout=pipelineLayout_;info.renderPass=renderPass_;info.subpass=0;
        const VkResult result=vkCreateGraphicsPipelines(device_,VK_NULL_HANDLE,1,&info,nullptr,&pipeline_);
        vkDestroyShaderModule(device_,fs,nullptr);vkDestroyShaderModule(device_,vs,nullptr);
        check(result,"Create graphics pipeline");
    }
    void createDepths() {
        // Give each swapchain image its own depth attachment so overlapping
        // frames never write the same depth image at once.
        for (size_t i=0;i<swapViews_.size();++i) {
            depths_.emplace_back();
            auto& resource=depths_.back();
            VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            image.imageType=VK_IMAGE_TYPE_2D;image.extent={extent_.width,extent_.height,1};
            image.mipLevels=1;image.arrayLayers=1;image.format=depthFormat_;image.tiling=VK_IMAGE_TILING_OPTIMAL;
            image.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;image.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
            image.samples=VK_SAMPLE_COUNT_1_BIT;image.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
            check(vkCreateImage(device_,&image,nullptr,&resource.image),"Create depth image");
            VkMemoryRequirements requirements{};vkGetImageMemoryRequirements(device_,resource.image,&requirements);
            VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            allocation.allocationSize=requirements.size;
            allocation.memoryTypeIndex=memoryType(requirements.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vkAllocateMemory(device_,&allocation,nullptr,&resource.memory),"Allocate depth memory");
            check(vkBindImageMemory(device_,resource.image,resource.memory,0),"Bind depth memory");
            VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image=resource.image;view.viewType=VK_IMAGE_VIEW_TYPE_2D;view.format=depthFormat_;
            view.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT;
            view.subresourceRange.levelCount=1;view.subresourceRange.layerCount=1;
            check(vkCreateImageView(device_,&view,nullptr,&resource.view),"Create depth view");
        }
    }
    void createFramebuffers() {
        for (size_t i=0;i<swapViews_.size();++i) {
            const VkImageView attachments[]={swapViews_[i],depths_[i].view};
            VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            info.renderPass=renderPass_;info.attachmentCount=2;info.pAttachments=attachments;
            info.width=extent_.width;info.height=extent_.height;info.layers=1;
            VkFramebuffer handle=VK_NULL_HANDLE;
            check(vkCreateFramebuffer(device_,&info,nullptr,&handle),"Create framebuffer");
            framebuffers_.push_back(handle);
        }
    }
    void buffer(VkDeviceSize size,VkBufferUsageFlags usage,const void* data,VkBuffer& handle,VkDeviceMemory& memory) {
        // Host-visible, coherent memory keeps this small example simple. Larger
        // renderers usually stage geometry into device-local memory instead.
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=size;info.usage=usage;info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(device_,&info,nullptr,&handle),"Create geometry buffer");
        VkMemoryRequirements requirements{};vkGetBufferMemoryRequirements(device_,handle,&requirements);
        VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        allocation.allocationSize=requirements.size;
        allocation.memoryTypeIndex=memoryType(requirements.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkAllocateMemory(device_,&allocation,nullptr,&memory),"Allocate geometry memory");
        check(vkBindBufferMemory(device_,handle,memory,0),"Bind geometry memory");
        void* mapped=nullptr;check(vkMapMemory(device_,memory,0,size,0,&mapped),"Map geometry memory");
        std::memcpy(mapped,data,static_cast<size_t>(size));vkUnmapMemory(device_,memory);
    }
    void createGeometry() {
        buffer(sizeof(vertices),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,vertices.data(),vertexBuffer_,vertexMemory_);
        buffer(sizeof(cubeIndices),VK_BUFFER_USAGE_INDEX_BUFFER_BIT,cubeIndices.data(),indexBuffer_,indexMemory_);
    }
    void createCommands() {
        // Reuse one primary command buffer per in-flight CPU frame; the pool
        // allows each buffer to be reset after its submission finishes.
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;pool.queueFamilyIndex=*families_.graphics;
        check(vkCreateCommandPool(device_,&pool,nullptr,&commandPool_),"Create command pool");
        VkCommandBufferAllocateInfo allocation{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocation.commandPool=commandPool_;allocation.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocation.commandBufferCount=static_cast<uint32_t>(commands_.size());
        check(vkAllocateCommandBuffers(device_,&allocation,commands_.data()),"Allocate command buffers");
    }
    void createSync() {
        // Fences let the CPU wait before reusing a frame's command buffer.
        // Semaphores order GPU acquisition, rendering and presentation.
        VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};fence.flags=VK_FENCE_CREATE_SIGNALED_BIT;
        for (size_t i=0;i<maxFramesInFlight;++i) {
            check(vkCreateSemaphore(device_,&semaphore,nullptr,&imageAvailable_[i]),"Create image semaphore");
            check(vkCreateFence(device_,&fence,nullptr,&inFlight_[i]),"Create frame fence");
        }
    }
    void record(VkCommandBuffer command,uint32_t imageIndex) {
        // Unlike OpenGL calls, these commands are recorded now and executed
        // later when the command buffer is submitted to the graphics queue.
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        check(vkBeginCommandBuffer(command,&begin),"Begin command buffer");
        VkClearValue clear[2]{};
        clear[0].color={{0.035f,0.065f,0.12f,1.0f}};clear[1].depthStencil={1.0f,0};
        VkRenderPassBeginInfo render{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        render.renderPass=renderPass_;render.framebuffer=framebuffers_[imageIndex];
        render.renderArea.extent=extent_;render.clearValueCount=2;render.pClearValues=clear;
        vkCmdBeginRenderPass(command,&render,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(command,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline_);
        VkViewport viewport{0.0f,0.0f,static_cast<float>(extent_.width),static_cast<float>(extent_.height),0.0f,1.0f};
        VkRect2D scissor{{0,0},extent_};
        vkCmdSetViewport(command,0,1,&viewport);vkCmdSetScissor(command,0,1,&scissor);
        const VkDeviceSize offset=0;
        vkCmdBindVertexBuffers(command,0,1,&vertexBuffer_,&offset);
        const Mat4 mvp=sceneMvp(state_.is3d,true,static_cast<float>(extent_.width)/extent_.height,state_.angle);
        vkCmdPushConstants(command,pipelineLayout_,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(mvp),&mvp);
        if (state_.is3d) {
            vkCmdBindIndexBuffer(command,indexBuffer_,0,VK_INDEX_TYPE_UINT16);
            vkCmdDrawIndexed(command,static_cast<uint32_t>(cubeIndices.size()),1,0,0,0);
        } else vkCmdDraw(command,3,1,0,0);
        vkCmdEndRenderPass(command);
        check(vkEndCommandBuffer(command),"End command buffer");
    }
    void drawFrame() {
        // First wait until this CPU frame's previous GPU submission is done.
        check(vkWaitForFences(device_,1,&inFlight_[currentFrame_],VK_TRUE,UINT64_MAX),"Wait for frame fence");
        uint32_t imageIndex=0;
        const VkResult acquired=vkAcquireNextImageKHR(device_,swapchain_,UINT64_MAX,imageAvailable_[currentFrame_],VK_NULL_HANDLE,&imageIndex);
        if (acquired==VK_ERROR_OUT_OF_DATE_KHR) { recreateSwapchain();return; }
        if (acquired!=VK_SUCCESS && acquired!=VK_SUBOPTIMAL_KHR) check(acquired,"Acquire swapchain image");
        // Only reset the fence after a successful acquire. Otherwise no submit
        // would signal it, and the next frame could wait forever.
        check(vkResetFences(device_,1,&inFlight_[currentFrame_]),"Reset frame fence");
        check(vkResetCommandBuffer(commands_[currentFrame_],0),"Reset command buffer");
        record(commands_[currentFrame_],imageIndex);
        VkPipelineStageFlags waitStage=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.waitSemaphoreCount=1;submit.pWaitSemaphores=&imageAvailable_[currentFrame_];submit.pWaitDstStageMask=&waitStage;
        submit.commandBufferCount=1;submit.pCommandBuffers=&commands_[currentFrame_];
        submit.signalSemaphoreCount=1;submit.pSignalSemaphores=&renderFinishedPerImage_[imageIndex];
        // Submission waits for the image to become available, executes the
        // recorded commands, then signals presentation and the CPU fence.
        check(vkQueueSubmit(graphicsQueue_,1,&submit,inFlight_[currentFrame_]),"Submit frame");
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount=1;present.pWaitSemaphores=&renderFinishedPerImage_[imageIndex];
        present.swapchainCount=1;present.pSwapchains=&swapchain_;present.pImageIndices=&imageIndex;
        const VkResult result=vkQueuePresentKHR(presentQueue_,&present);
        if (result==VK_ERROR_OUT_OF_DATE_KHR || result==VK_SUBOPTIMAL_KHR || state_.framebufferResized) {
            state_.framebufferResized=false;recreateSwapchain();
        } else check(result,"Present frame");
        currentFrame_=(currentFrame_+1)%maxFramesInFlight;
        tick(window_,state_);
    }
    void recreateSwapchain() {
        // A minimized window has zero extent. Wait for a nonzero size before
        // rebuilding, and let the device finish using the old framebuffers.
        int width=0,height=0;glfwGetFramebufferSize(window_,&width,&height);
        while ((!width || !height) && !glfwWindowShouldClose(window_)) {
            glfwWaitEvents();glfwGetFramebufferSize(window_,&width,&height);
        }
        if (glfwWindowShouldClose(window_)) return;
        check(vkDeviceWaitIdle(device_),"Wait before swapchain rebuild");
        cleanupSwapchain();createSwapchainObjects();
    }
    void cleanupSwapchain() {
        if (!device_) return;
        // Destroy dependents before their images, render pass and swapchain.
        for (auto semaphore:renderFinishedPerImage_) vkDestroySemaphore(device_,semaphore,nullptr);
        renderFinishedPerImage_.clear();
        for (auto framebuffer:framebuffers_) vkDestroyFramebuffer(device_,framebuffer,nullptr);
        framebuffers_.clear();
        for (auto& d:depths_) {
            if (d.view) vkDestroyImageView(device_,d.view,nullptr);
            if (d.image) vkDestroyImage(device_,d.image,nullptr);
            if (d.memory) vkFreeMemory(device_,d.memory,nullptr);
        }
        depths_.clear();
        if (pipeline_) vkDestroyPipeline(device_,pipeline_,nullptr);
        pipeline_=VK_NULL_HANDLE;
        if (pipelineLayout_) vkDestroyPipelineLayout(device_,pipelineLayout_,nullptr);
        pipelineLayout_=VK_NULL_HANDLE;
        if (renderPass_) vkDestroyRenderPass(device_,renderPass_,nullptr);
        renderPass_=VK_NULL_HANDLE;
        for (auto view:swapViews_) vkDestroyImageView(device_,view,nullptr);
        swapViews_.clear();swapImages_.clear();
        if (swapchain_) vkDestroySwapchainKHR(device_,swapchain_,nullptr);
        swapchain_=VK_NULL_HANDLE;
    }
    void cleanup() {
        if (device_) {
            // Explicitly wait before freeing memory and synchronization objects
            // that submitted commands may still reference.
            vkDeviceWaitIdle(device_);
            for (size_t i=0;i<maxFramesInFlight;++i) {
                if (imageAvailable_[i]) vkDestroySemaphore(device_,imageAvailable_[i],nullptr);
                if (inFlight_[i]) vkDestroyFence(device_,inFlight_[i],nullptr);
            }
            if (commandPool_) vkDestroyCommandPool(device_,commandPool_,nullptr);
            if (vertexBuffer_) vkDestroyBuffer(device_,vertexBuffer_,nullptr);
            if (indexBuffer_) vkDestroyBuffer(device_,indexBuffer_,nullptr);
            if (vertexMemory_) vkFreeMemory(device_,vertexMemory_,nullptr);
            if (indexMemory_) vkFreeMemory(device_,indexMemory_,nullptr);
            cleanupSwapchain();
            vkDestroyDevice(device_,nullptr);
        }
        if (surface_ && instance_) vkDestroySurfaceKHR(instance_,surface_,nullptr);
        if (instance_) vkDestroyInstance(instance_,nullptr);
        if (window_) glfwDestroyWindow(window_);
    }
};
}

int runVulkan(SceneState state) {
    VulkanApp app(std::move(state));
    app.run();
    return 0;
}
