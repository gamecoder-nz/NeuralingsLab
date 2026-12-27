#pragma once
#include "../Networking/validation_status.hpp"
#include <imgui.h>

inline void DrawValidation(const Lab::Dashboard& d,bool connected,bool received,bool& show) {
    ImGui::SetNextWindowSize(ImVec2(395,415),ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(860,24),ImGuiCond_FirstUseEver);
    if(ImGui::Begin("Training & validation",&show)) {
        if(!connected) ImGui::TextDisabled("Disconnected - last received data");
        if(!received) ImGui::TextDisabled("Waiting for validation status...");
        else {
            ImGui::Text("Next check   After environment %llu",(unsigned long long)d.next);
            ImGui::Text("Validated brains   %u      Queued   %u",d.promoted,d.queued);
            if(d.errors) ImGui::TextColored(ImVec4(1,.55f,.3f,1),"%u errors - check server log",d.errors);
            if(d.active && d.total) {
                ImGui::Text("Testing #%llu     %u / %u trials",(unsigned long long)d.active,d.done,d.total);
                ImGui::ProgressBar(float(d.done)/d.total,ImVec2(-1,0));
            } else ImGui::TextDisabled("Validator idle");
            ImGui::Separator();
            if(d.history.empty()) ImGui::TextWrapped("Waiting for a completed benchmark. Training continues independently.");
            else {
                auto& s=d.history.back();
                ImGui::Text("Environment #%llu   |   %u trials",(unsigned long long)s.environment,s.trials);
                ImGui::TextColored(ImVec4(.42f,.87f,.75f,1),"Survival   %.2f%%",s.Survival());
                if(d.history.size()>1) {
                    auto old=d.history[d.history.size()-2].Survival();
                    ImGui::SameLine();
                    ImGui::TextDisabled("   %+.2f pp",s.Survival()-old);
                }
                ImGui::Text("Collision %.2f%%    Starvation %.2f%%",100.*s.collisions/s.trials,100.*s.starvation/s.trials);
                ImGui::Text("%u / %u passed    %u reused",s.passed,s.brains,s.reused);
                std::vector<float> series;
                for(auto row:d.history) series.push_back(float(row.Survival()));
                if(series.size()>1)
                    ImGui::PlotLines("##survival",series.data(),int(series.size()),0,"Survival %",0,100,ImVec2(-1,70));
                if(ImGui::BeginTable("Runs",4,ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY,ImVec2(0,130))) {
                    ImGui::TableSetupColumn("World"); ImGui::TableSetupColumn("Survival");
                    ImGui::TableSetupColumn("Passed"); ImGui::TableSetupColumn("Reused");
                    ImGui::TableHeadersRow();
                    for(auto it=d.history.rbegin();it!=d.history.rend();++it) {
                        ImGui::TableNextColumn(); ImGui::Text("%llu",(unsigned long long)it->environment);
                        ImGui::TableNextColumn(); ImGui::Text("%.2f%%",it->Survival());
                        ImGui::TableNextColumn(); ImGui::Text("%u",it->passed);
                        ImGui::TableNextColumn(); ImGui::Text("%u",it->reused);
                    }
                    ImGui::EndTable();
                }
            }
        }
    }
    ImGui::End();
}
