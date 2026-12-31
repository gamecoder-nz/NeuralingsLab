#include "validation_ui.hpp"
#include <string_view>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "client.hpp"
#include "replay_ui.hpp"
#include "collision_ui.hpp"
#include "statistics.hpp"
#include "brain_library_ui.hpp"
#include <chrono>

namespace
{
    void DrawNeuraling(
        SDL_Renderer* renderer,
        const NeuralingSnapshot& neuraling,
        bool selected
    )
    {
        constexpr float length = 5.0f;
        constexpr float halfWidth = 3.0f;

        const float c = std::cos(neuraling.Heading);
        const float s = std::sin(neuraling.Heading);

        const float localX[3] = { length, -length, -length };
        const float localY[3] = { 0.0f, halfWidth, -halfWidth };

        SDL_Vertex vertices[3]{};

        for (int i = 0; i < 3; ++i)
        {
            const float rx = localX[i] * c - localY[i] * s;
            const float ry = localX[i] * s + localY[i] * c;

            vertices[i].position.x = neuraling.X + rx;
            vertices[i].position.y = neuraling.Y + ry;
            vertices[i].color = selected
                ? SDL_FColor{0.2f, 0.6f, 1.0f, 1.0f}
                : neuraling.Speed<0 ? SDL_FColor{1.f,0.42f,0.12f,1.f}
                                    : SDL_FColor{1.0f, 1.0f, 0.0f, 1.0f};
        }

        SDL_RenderGeometry(renderer, nullptr, vertices, 3, nullptr, 0);
    }

    const NeuralingSnapshot* FindSelected(
        const WorldSnapshot& snapshot,
        uint32_t selectedId
    )
    {
        for (const auto& neuraling : snapshot.Neuralings)
        {
            if (neuraling.Id == selectedId)
                return &neuraling;
        }
        return nullptr;
    }
}

int main(int argc, char** argv)
{
    const std::string host = argc >= 2 ? argv[1] : "127.0.0.1";
    constexpr uint16_t port = 5051;
    if (argc>3 || (argc==3 && std::string_view(argv[2])!="5051")) return 1;
    const std::string title = "Neuralings Lab - " + host + ":5051";
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        title.c_str(),
        1280,
        720,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );

    if (window == nullptr)
        return 1;

    SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer == nullptr)
        return 1;

    SDL_SetRenderVSync(renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = "imgui_training.ini";
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    Client client;
    client.Connect(host, port);

    bool running = true;
    bool paused = false;
    uint32_t selectedId = UINT32_MAX;

    WorldSnapshot snapshot;
    bool hasSnapshot = false;
    std::vector<StatisticsSample> statisticsHistory;
    bool receivedStatistics = false;
    Ancestry::Catalogue catalogue;
    bool receivedCatalogue = false, showBrains = false;
    auto lastStatisticsRequest = std::chrono::steady_clock::now() - std::chrono::seconds(5);

    Lab::Dashboard dashboard;
    ReplayUI replay;
    bool showDiagnostics=true;
    bool showValidation=true, receivedValidation=false;
    while (running)
    {
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_QUIT)
                running = false;

            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event.button.button == SDL_BUTTON_LEFT &&
                !ImGui::GetIO().WantCaptureMouse &&
                hasSnapshot)
            {
                int windowWidth = 0;
                int windowHeight = 0;
                SDL_GetWindowSize(window, &windowWidth, &windowHeight);

                const float scale = std::min(
                    static_cast<float>(windowWidth) / snapshot.Width,
                    static_cast<float>(windowHeight) / snapshot.Height
                );

                const float offsetX =
                    (static_cast<float>(windowWidth) - snapshot.Width * scale) * 0.5f;
                const float offsetY =
                    (static_cast<float>(windowHeight) - snapshot.Height * scale) * 0.5f;

                const float worldX = (event.button.x - offsetX) / scale;
                const float worldY = (event.button.y - offsetY) / scale;

                float closestDistanceSquared = 15.0f * 15.0f;
                uint32_t closestId = UINT32_MAX;

                for (const auto& neuraling : snapshot.Neuralings)
                {
                    const float dx = neuraling.X - worldX;
                    const float dy = neuraling.Y - worldY;
                    const float distanceSquared = dx * dx + dy * dy;

                    if (distanceSquared < closestDistanceSquared)
                    {
                        closestDistanceSquared = distanceSquared;
                        closestId = neuraling.Id;
                    }
                }

                selectedId = closestId;
            }
        }

        WorldSnapshot latest;
        if (client.GetLatestSnapshot(latest))
        {
            snapshot = std::move(latest);
            hasSnapshot = true;
        }

        if (client.TakeBrainCatalogue(catalogue)) receivedCatalogue = true;
        if (client.TakeStatisticsHistory(statisticsHistory))
            receivedStatistics = true;
        const auto now = std::chrono::steady_clock::now();
        if (client.IsConnected() && now - lastStatisticsRequest >= std::chrono::seconds(5))
        {
            client.RequestStatistics();
            lastStatisticsRequest = now;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        if (StatisticsUI::Draw(hasSnapshot ? &snapshot : nullptr, statisticsHistory,
                               client.IsConnected(), receivedStatistics))
        {
            client.RequestStatistics();
            lastStatisticsRequest = std::chrono::steady_clock::now();
        }

        if (showBrains)
            DrawBrainLibrary(showBrains, catalogue, receivedCatalogue, client.IsConnected());
        if (client.TakeValidation(dashboard)) receivedValidation=true;
        DrawDiagnostics(client,showDiagnostics,replay.open);
        replay.Draw(client,dashboard);
        if (showValidation) DrawValidation(dashboard,client.IsConnected(),receivedValidation,showValidation);
        ImGui::Begin("Server");
        ImGui::Checkbox("Collision diagnostics",&showDiagnostics);
        ImGui::Checkbox("Independent validation",&replay.panel);
        ImGui::Checkbox("Trial replay",&replay.open);
        ImGui::Checkbox("Training & validation",&showValidation);
        if (client.IsConnected())
        {
            TrainingStatus timer;
            if (client.GetTrainingStatus(timer))
            {
                paused=timer.paused;
                ImGui::Text("Environment #%llu", static_cast<unsigned long long>(timer.environment));
                ImGui::TextColored(ImVec4(0.42f, 0.87f, 0.75f, 1.0f),
                    "Refresh (real time, est.)  %s", timer.Countdown().c_str());
                ImGui::TextDisabled("%.1f sim seconds left  |  %.2fx", timer.remaining, timer.speed);
            }
            else ImGui::TextDisabled("Waiting for training timer...");
            ImGui::Separator();
        }
        ImGui::Checkbox("Brain library", &showBrains);
        ImGui::Text("Host: %s:%u", host.c_str(), static_cast<unsigned>(port));
        ImGui::Text("Status: %s", client.IsConnected() ? "Connected" : "Disconnected");

        if (hasSnapshot)
        {
            ImGui::Text("Simulation time: %.1f s", snapshot.SimulationTime);
            ImGui::Text("Tick: %llu", static_cast<unsigned long long>(snapshot.Tick));
            ImGui::Text("Replacements: %llu", static_cast<unsigned long long>(snapshot.Replacements));
            ImGui::Text("Neuralings: %zu", snapshot.Neuralings.size());
            ImGui::Text("Food: %zu", snapshot.Food.size());
        }

        if (ImGui::Button(paused ? "Resume" : "Pause"))
        {
            paused = !paused;
            if (paused)
                client.Pause();
            else
                client.Resume();
        }

        ImGui::SameLine();
        if (ImGui::Button("Save"))
            client.Save();

        ImGui::SameLine();
        if (ImGui::Button("Drop Food"))
            client.DropFood();

        ImGui::End();

        if (hasSnapshot)
        {
            if (const NeuralingSnapshot* selected = FindSelected(snapshot, selectedId))
            {
                ImGui::Begin("Neuraling");
                ImGui::Text("ID: %u", selected->Id);
                ImGui::Text("Fitness: %.2f", selected->Fitness);
                ImGui::Text("Age: %.2f", selected->Age);
                ImGui::Text("Energy: %.2f", selected->Energy);
                ImGui::Text("Hunger: %.3f", selected->Hunger);
                ImGui::Text("Velocity: %+.2f   %s", selected->Speed, selected->Speed<0?"Reverse":selected->Speed>0?"Forward":"Stopped");
                ImGui::Text("Good food: %d", selected->GoodFoodCount);
                ImGui::Text("Bad food: %d", selected->BadFoodCount);

                if (ImGui::TreeNode("Inputs"))
                {
                    static const char* names[13] =
                    {
                        "Food Distance", "Food Direction", "Signed velocity", "Hunger",
                        "Ray -90", "Ray -60", "Ray -30", "Ray 0",
                        "Ray +30", "Ray +60", "Ray +90",
                        "Reserved 1", "Reserved 2"
                    };

                    for (int i = 0; i < 13; ++i)
                        ImGui::Text("%s: %.3f", names[i], selected->Inputs[i]);
                    ImGui::TreePop();
                }

                if (ImGui::TreeNode("Outputs"))
                {
                    ImGui::Text("Steering: %.3f", selected->Outputs[0]);
                    ImGui::Text("Acceleration: %.3f", selected->Outputs[1]);
                    ImGui::Text("Eat: %.3f", selected->Outputs[2]);
                    ImGui::TreePop();
                }

                ImGui::End();
            }
        }

        SDL_SetRenderDrawColor(renderer, 20, 20, 20, 255);
        SDL_RenderClear(renderer);

        if (hasSnapshot && snapshot.Width > 0.0f && snapshot.Height > 0.0f)
        {
            int outputWidth = 0;
            int outputHeight = 0;
            SDL_GetCurrentRenderOutputSize(renderer, &outputWidth, &outputHeight);

            const float scale = std::min(
                static_cast<float>(outputWidth) / snapshot.Width,
                static_cast<float>(outputHeight) / snapshot.Height
            );

            const float offsetX =
                (static_cast<float>(outputWidth) - snapshot.Width * scale) * 0.5f;
            const float offsetY =
                (static_cast<float>(outputHeight) - snapshot.Height * scale) * 0.5f;

            SDL_SetRenderScale(renderer, scale, scale);
            SDL_SetRenderViewport(renderer, nullptr);

            const float translatedOffsetX = offsetX / scale;
            const float translatedOffsetY = offsetY / scale;

            SDL_SetRenderDrawColor(renderer, 70, 70, 70, 255);

            for (int32_t y = 0; y < snapshot.GridHeight; ++y)
            {
                for (int32_t x = 0; x < snapshot.GridWidth; ++x)
                {
                    const std::size_t index =
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(snapshot.GridWidth) +
                        static_cast<std::size_t>(x);

                    if (index >= snapshot.SolidGrid.size() || snapshot.SolidGrid[index] == 0)
                        continue;

                    SDL_FRect rect{
                        translatedOffsetX + static_cast<float>(x * snapshot.CellSize),
                        translatedOffsetY + static_cast<float>(y * snapshot.CellSize),
                        static_cast<float>(snapshot.CellSize),
                        static_cast<float>(snapshot.CellSize)
                    };
                    SDL_RenderFillRect(renderer, &rect);
                }
            }

            SDL_SetRenderDrawColor(renderer, 0, 255, 0, 255);
            for (const auto& food : snapshot.Food)
            {
                SDL_FRect foodRect{
                    translatedOffsetX + food.X - 2.0f,
                    translatedOffsetY + food.Y - 2.0f,
                    4.0f,
                    4.0f
                };
                SDL_RenderFillRect(renderer, &foodRect);
            }

            for (const auto& neuraling : snapshot.Neuralings)
            {
                NeuralingSnapshot translated = neuraling;
                translated.X += translatedOffsetX;
                translated.Y += translatedOffsetY;
                DrawNeuraling(renderer, translated, neuraling.Id == selectedId);
            }

            SDL_SetRenderScale(renderer, 1.0f, 1.0f);
        }

        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    client.Disconnect();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
