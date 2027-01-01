#include "engine/platform/overlay.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <stdexcept>
#include <utility>

namespace odl::platform {

Overlay::Overlay(SDL_Window* window, const render::Device& device, VkRenderPass render_pass) : device_(device) {
    ImGui::CreateContext();
    // No ImGui settings or log are saved between runs.
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().LogFilename = nullptr;
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = render::Device::api_version;
    info.Instance = device.instance();
    info.PhysicalDevice = device.physical();
    info.Device = device.handle();
    info.QueueFamily = device.queue_family();
    info.Queue = device.queue();
    info.DescriptorPoolSize = IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE;
    // One frame is in flight at a time, and 2 is the minimum that ImGui accepts.
    info.MinImageCount = 2;
    info.ImageCount = 2;
    info.PipelineInfoMain.RenderPass = render_pass;
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.CheckVkResultFn = [](VkResult result) { render::check(result, "draw the overlay"); };
    if (!ImGui_ImplSDL3_InitForVulkan(window) || !ImGui_ImplVulkan_Init(&info)) {
        ImGui::DestroyContext();
        throw std::runtime_error("Dear ImGui does not start");
    }
}

Overlay::~Overlay() {
    device_.wait_idle();
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

void Overlay::handle(const SDL_Event& event) { ImGui_ImplSDL3_ProcessEvent(&event); }

void Overlay::leave_the_cursor() { ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; }

void Overlay::begin_frame() {
    if (std::exchange(frame_begun_, true)) {
        ImGui::EndFrame();
    }
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void Overlay::draw(VkCommandBuffer commands) {
    frame_begun_ = false;
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commands);
}

} // namespace odl::platform
