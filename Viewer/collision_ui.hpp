#pragma once
#include "client.hpp"
#include <imgui.h>

inline void DrawImpactSummary(const char* label,const Lab::CollisionSummary& s) {
    ImGui::Separator();
    if(!s.world) { ImGui::TextDisabled("%s | awaiting report",label);return; }
    ImGui::Text("%s #%u  |  %u collisions",label,s.world,s.count);
    if(!s.count) return;
    auto pct=[&](unsigned n){return 100.*n/s.count;};
    unsigned seen=s.count-s.unseen;
    ImGui::Text("Reversing at impact %u (%.1f%%)",s.reverseHits,pct(s.reverseHits));
    ImGui::Text("Mean impact speed %.1f   Steering cost %.1f",s.speed/s.count,s.cost/s.count);
    ImGui::Text("No matching ray %.1f%%   Late warning %.1f%%",pct(s.unseen),pct(s.late));
    if(seen) ImGui::Text("When seen: %.3fs lead   %.1f units away",s.lead/seen,s.distance/seen);
    ImGui::Text("Turn command %.1f%%   Brake command %.1f%%",pct(s.turn),pct(s.brake));
    ImGui::Text("Food signal %.1f%%   Both sides close %.1f%%",pct(s.food),pct(s.narrow));
}
inline void DrawDiagnostics(Client& client,bool& show,bool& replay) {
    if(!show) return;
    ImGui::SetNextWindowSize({450,530},ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({455,38},ImGuiCond_FirstUseEver);
    if(ImGui::Begin("Collision diagnostics",&show)) {
        auto s=client.DiagnosticsStatus();
        if(ImGui::Button("Open trial replay")) replay=true;
        ImGui::SameLine();
        if(!client.IsConnected()) ImGui::TextDisabled("Disconnected | last results");
        else if(s.active) ImGui::Text("%s #%u  %u / %u",s.independent?"Independent":"Standard",s.active,s.done,s.total);
        else ImGui::TextDisabled("Waiting for next report");
        if(s.active && s.total) ImGui::ProgressBar(float(s.done)/s.total);
        if(s.errors) ImGui::TextColored({1,.55f,.3f,1},"%u errors | see server console",s.errors);
        DrawImpactSummary("Standard",s.standard);
        if(s.baseline.world && s.standard.world!=s.baseline.world) DrawImpactSummary("First standard",s.baseline);
        DrawImpactSummary("Independent",s.holdout);
        ImGui::Separator();
        ImGui::TextWrapped("Percentages cover collisions only. Warning uses the first ray reaching the struck cell in the last 2 seconds. Late means 0.25s or less.");
        ImGui::TextWrapped("The final 0.5s is checked for turn or brake commands of at least 25%%, food input and both side rays within 1.5 cells. Steering cost is the mean fitness deduction in that window.");
    }
    ImGui::End();
}
