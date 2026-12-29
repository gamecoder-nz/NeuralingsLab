#pragma once
#include "selection_ui.hpp"
#include "../Networking/validation_status.hpp"
#include <imgui.h>

inline void DrawValidation(const Lab::Dashboard& d,bool connected,bool received,bool& show) {
    ImGui::SetNextWindowSize(ImVec2(410,585),ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(840,24),ImGuiCond_FirstUseEver);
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
            auto streak=d.ReuseStreak();
            if(streak)
                ImGui::TextColored(ImVec4(1,.76f,.27f,1),"Fully reused checks in a row: %u%s",streak,streak==100?"+":"");
            else ImGui::TextDisabled("Fully reused checks in a row: 0");
            DrawSelection(d);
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
                ImGui::Text("Best #%llu   %.1f%%    Top 10   %.1f%%",
                    (unsigned long long)s.bestId,s.Peak(),s.Top());
                ImGui::Text("At least 50%%   %u    Record   %.1f%%",s.half,100.*d.record/s.Count());
                static int metric=0;
                const char* labels[]={"Overall survival %","Best brain %","Top 10 mean %","Brains at or above 50%","New evaluations"};
                ImGui::Combo("Trend",&metric,labels,5);
                std::vector<float> series;
                for(auto row:d.history)
                    series.push_back(float(metric==0?row.Survival():metric==1?row.Peak():metric==2?row.Top():metric==3?row.half:row.brains-row.reused));
                if(series.size()>1)
                    ImGui::PlotLines("##trend",series.data(),int(series.size()),0,labels[metric],0,100,ImVec2(-1,70));
                if(ImGui::CollapsingHeader("Latest seed results",ImGuiTreeNodeFlags_DefaultOpen)) {
                    ImGui::TextDisabled("Early = collision within one second");
                    if(ImGui::BeginTable("Seeds",5,ImGuiTableFlags_RowBg|ImGuiTableFlags_ScrollY,ImVec2(0,145))) {
                        for(auto name:{"Seed","Alive %","Hits","Starved","Early"}) ImGui::TableSetupColumn(name);
                        ImGui::TableSetupScrollFreeze(0,1);
                        ImGui::TableHeadersRow();
                        unsigned id=d.firstSeed;
                        for(auto cell:d.seeds) {
                            ImGui::TableNextColumn(); ImGui::Text("%u",id++);
                            ImGui::TableNextColumn(); ImGui::Text("%.1f",100.*cell.survived/s.brains);
                            ImGui::TableNextColumn(); ImGui::Text("%u",cell.collision);
                            ImGui::TableNextColumn(); ImGui::Text("%u",cell.starvation);
                            ImGui::TableNextColumn(); ImGui::Text("%u",cell.early);
                        }
                        ImGui::EndTable();
                    }
                }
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
