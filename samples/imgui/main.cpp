/*
* Dear ImGui on an EVA window: ImGui's demo window and a small panel, drawn straight
* into the swapchain image of each frame.
*
* Usage: sample-imgui [--frames N]
*   --frames N  render N frames, then exit
*/
#include "eva-runtime.h"
#include "imgui.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace eva;


// Input that reaches the app: what the UI does not take
static int sceneClicks = 0;
static int sceneKeys = 0;


int main(int argc, char** argv)
{
    uint64_t frameLimit = 0;   // 0: until the window closes
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--frames") == 0)
            frameLimit = std::strtoull(argv[i + 1], nullptr, 10);

    Device device = Runtime::get().device({
        .enableGraphicsQueues = true,
        .enableWindow = true,
    });

    Window window = Runtime::get().createWindow({
        .title = "EVA + Dear ImGui",
        .width = 1280,
        .height = 800,
        .device = device,
        .swapChainImageUsage = IMAGE_USAGE::COLOR_ATTACHMENT,
        // UNORM: ImGui's colors are already sRGB-encoded; an _SRGB swapchain would encode them again
        .swapChainImageFormat = FORMAT::B8G8R8A8_UNORM,
    });

    window.initImGui();

    window.setMouseButtonCallback([](int button, int action, double xpos, double ypos) {
        if (action == 1)    // GLFW_PRESS
            ++sceneClicks;
    });
    window.setKeyCallback([](int key, int action, int mods) {
        if (action == 1)    // GLFW_PRESS
            ++sceneKeys;
    });

    Queue queue = device.queue(queue_graphics);

    // The UI changes every frame, so each frame in flight records its own command buffer
    const uint32_t MAX_FRAMES_IN_FLIGHT = 2;
    CommandBuffer cmd[MAX_FRAMES_IN_FLIGHT];
    Semaphore imageWritable[MAX_FRAMES_IN_FLIGHT];
    Fence frameDone[MAX_FRAMES_IN_FLIGHT];
    for (uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i)
    {
        cmd[i] = device.newCommandBuffer(queue_graphics, COMMAND_POOL_CREATE::RESET_COMMAND_BUFFER);
        imageWritable[i] = device.createSemaphore();
        frameDone[i] = device.createFence(true);
    }

    std::array<float, 4> background = { 0.10f, 0.11f, 0.13f, 1.0f };
    bool showDemo = true;
    uint64_t frame = 0;

    while (!window.shouldClose() && (frameLimit == 0 || frame < frameLimit))
    {
        window.pollEvents();

        const uint32_t f = frame % MAX_FRAMES_IN_FLIGHT;
        frameDone[f].wait(true);    // cmd[f] and imageWritable[f] are free again

        window.newImGuiFrame();
        if (showDemo)
            ImGui::ShowDemoWindow(&showDemo);

        ImGui::Begin("EVA", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("Swapchain %u x %u px", window.width(), window.height());
        ImGui::Text("%.1f FPS", ImGui::GetIO().Framerate);
        ImGui::ColorEdit3("Background", background.data());
        ImGui::Checkbox("Demo window", &showDemo);
        ImGui::Separator();
        ImGui::Text("Clicks outside the UI: %d", sceneClicks);
        ImGui::Text("Keys outside the UI: %d", sceneKeys);
        ImGui::End();

        auto [prePresentCmd, imagePresentable] = window.getNextPresentingContext(imageWritable[f]);
        Image target = window.swapChainImages()[window.presentingImageIndex()];

        cmd[f].begin(COMMAND_BUFFER_USAGE::ONE_TIME_SUBMIT)
            // Waits for imageWritable[f] at COLOR_ATTACHMENT_OUTPUT (see the submit below)
            .barrier(
                SYNC_SCOPE(PIPELINE_STAGE::COLOR_ATTACHMENT_OUTPUT)
                / target(IMAGE_LAYOUT::UNDEFINED, IMAGE_LAYOUT::COLOR_ATTACHMENT)
                / SYNC_SCOPE::COLOR_ATTACHMENT_WRITE);
        window.renderImGui(cmd[f], target, background);
        cmd[f]
            .barrier(SYNC_SCOPE::COLOR_ATTACHMENT_WRITE / target / SYNC_SCOPE::PRESENT_SRC)
        .end();

        queue << imageWritable[f](PIPELINE_STAGE::COLOR_ATTACHMENT_OUTPUT)
              / cmd[f]
              / imagePresentable
            << frameDone[f];

        window.present(queue);
        ++frame;
    }

    queue.waitIdle();
    window.shutdownImGui();

    printf("Rendered %llu frame(s) at %u x %u px\n",
        (unsigned long long)frame, window.width(), window.height());
    return 0;
}
