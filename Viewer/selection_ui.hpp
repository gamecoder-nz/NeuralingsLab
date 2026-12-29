#pragma once
#include "../Networking/validation_status.hpp"
#include <imgui.h>
#include <cfloat>

inline void DrawSelection(const Lab::Dashboard& data) {
    if(!ImGui::CollapsingHeader("Candidate selection")) return;
    if(data.selection.empty()) {
        ImGui::TextWrapped("First selection at the end of the current world.");
        return;
    }
    auto& s=data.selection.back();
    ImGui::Text("World %llu    +%u admitted    -%u removed",
        (unsigned long long)s.world,s.admitted,s.removed);
    ImGui::Text("Elite %u/50    Recent %u/30    Diverse %u/20",s.elite,s.recent,s.experimental);
    if(s.reserve)
        ImGui::TextDisabled("Reserve seats filled: %u",s.reserve);
    ImGui::Text("Mean genetic distance (RMS)  %.4f",s.diversity);
    if(s.recent) ImGui::Text("Lowest selected recent fitness  %.1f",s.cutoff);
    ImGui::TextDisabled("Eligibility across %u scans in this world",s.scans);
    ImGui::Text("Unique eligible %u    Repeats %u",s.eligible,s.duplicate);
    ImGui::Text("Under age %u    Too few meals %u",s.young,s.meals);
    ImGui::Text("Low meal accuracy %u    Invalid %u",s.accuracy,s.invalid);
    ImGui::TextDisabled("10-world pool exclusions");
    ImGui::Text("No place %u    Too similar %u",s.unselected,s.tooClose);
    static int mode=0;
    const char* metrics[]={"Admissions","Removals","Eligible genomes","Genetic distance"};
    ImGui::Combo("##selectionTrend",&mode,metrics,4);
    std::vector<float> values;
    for(auto& row:data.selection)
        values.push_back(float(mode==0?row.admitted:mode==1?row.removed:mode==2?row.eligible:row.diversity));
    if(values.size()>1)
        ImGui::PlotLines("##selection",values.data(),int(values.size()),0,metrics[mode],0,
            mode<2?100.f:std::max(0.001f,*std::max_element(values.begin(),values.end())*1.05f),ImVec2(-1,75));
    ImGui::TextDisabled("Turnover compares successive worlds.");
    ImGui::TextDisabled("Reuse counts previously tested candidates.");
}
