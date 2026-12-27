#pragma once
#include "../Core/brain_genome.hpp"
#include <imgui.h>

inline void DrawBrainLibrary(bool& open, const Ancestry::Catalogue& catalogue,
                             bool received, bool connected) {
    ImGui::SetNextWindowSize(ImVec2(710,400), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Ancestral brain library", &open)) {
        if (!connected) ImGui::TextDisabled("Disconnected. Last received data only.");
        if (!received) ImGui::TextDisabled("Waiting for the server's archive...");
        else {
            if (!catalogue.healthy)
                ImGui::TextColored(ImVec4(1,0.6f,0.2f,1),"Archive error. Check the server console.");
            ImGui::Text("%zu / %u candidates  |  Independent trials pending",
                        catalogue.rows.size(), Ancestry::Capacity);
            ImGui::TextDisabled("Age 500s or more, 10+ good meals, 95%% success. Scans every 300 simulation seconds.");
            if (catalogue.rows.empty()) ImGui::TextWrapped("No qualifying brains yet.");
            else if (ImGui::BeginTable("Candidates",7,ImGuiTableFlags_RowBg |
                     ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable |
                     ImGuiTableFlags_ScrollY)) {
                ImGui::TableSetupScrollFreeze(0,1);
                for (auto title : {"Brain","Source ID","Age (s)","Good / bad","Feeding","Fitness","Saved (h)"})
                    ImGui::TableSetupColumn(title);
                ImGui::TableHeadersRow();
                for (auto& r : catalogue.rows) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::Text("%llu",static_cast<unsigned long long>(r.id));
                    ImGui::TableNextColumn(); ImGui::Text("%u",r.source);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f",r.age);
                    ImGui::TableNextColumn(); ImGui::Text("%d / %d",r.good,r.bad);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f%%",100*r.Rate());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f",r.fitness);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f",r.time/3600);
                }
                ImGui::EndTable();
            }
        }
    }
    ImGui::End();
}
