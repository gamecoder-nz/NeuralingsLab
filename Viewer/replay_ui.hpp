#pragma once
#include "client.hpp"
#include <imgui.h>
#include <algorithm>
#include <cmath>

class ReplayUI {
    Lab::Recording clip;
    Lab::Impact impact;
    int world=660,brain=3103,seed=731003,tick=0;
    bool independent=false,waiting=false,playing=false,failed=false,zoom=false;
    float rate=1,partial=0;
    double started=0;

    void Panel(Client& client) {
        ImGui::SetNextWindowSize({415,338},ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos({18,326},ImGuiCond_FirstUseEver);
        if(ImGui::Begin("Independent validation",&panel)) {
            auto d=client.IndependentStatus();
            if(ImGui::Button("Open trial replay")) open=true;
            ImGui::SameLine();
            ImGui::Text("Production: %u unique",d.unique);
            if(!client.IsConnected()) ImGui::TextDisabled("Disconnected | last known results");
            else if(!d.next) ImGui::TextDisabled("Waiting for server status...");
            else if(d.active) {
                ImGui::Text("World %llu   %u / %u trials",(unsigned long long)d.active,d.done,d.total);
                ImGui::ProgressBar(float(d.done)/std::max(1u,d.total));
            } else ImGui::Text("Scheduled every 50 worlds | next #%llu",(unsigned long long)d.next);
            if(d.errors) ImGui::TextColored({1,.55f,.3f,1},"%u errors | see server console",d.errors);
            if(d.world) {
                ImGui::Separator();
                ImGui::Text("World %llu | seeds %u - %u",(unsigned long long)d.world,d.seed,d.seed+99);
                ImGui::TextDisabled("Select a brain to replay its first seed.");
                if(ImGui::BeginTable("scores",5,ImGuiTableFlags_RowBg)) {
                    for(auto name:{"Brain","Alive","Fed","Accuracy","Result"}) ImGui::TableSetupColumn(name);
                    ImGui::TableHeadersRow();
                    for(auto r:d.scores) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        auto label="#"+std::to_string(r.id);
                        if(ImGui::Selectable(label.c_str())) {
                            open=true; independent=true; world=int(d.world); brain=int(r.id); seed=int(d.seed);
                        }
                        ImGui::TableNextColumn();ImGui::Text("%u%%",r.survived);
                        ImGui::TableNextColumn();ImGui::Text("%u%%",r.fed);
                        ImGui::TableNextColumn();ImGui::Text("%.1f%%",r.Accuracy());
                        ImGui::TableNextColumn();
                        if(r.passed) ImGui::TextColored({.3f,.95f,.7f,1},"PASS");
                        else ImGui::TextDisabled("Fail");
                    }
                    ImGui::EndTable();
                }
            }
        }
        ImGui::End();
    }

    void Map() {
        auto& f=clip.frames[tick];
        auto p=ImGui::GetCursorScreenPos(), area=ImGui::GetContentRegionAvail();
        if(area.x<10||area.y<10) return;
        auto draw=ImGui::GetWindowDrawList();
        float scale=std::min(area.x/clip.width,area.y/clip.height)*(zoom?4.f:1.f);
        float ox=p.x+area.x*.5f-(zoom?f.X:clip.width*.5f)*scale;
        float oy=p.y+area.y*.5f-(zoom?f.Y:clip.height*.5f)*scale;
        auto xy=[&](float x,float y){return ImVec2(ox+x*scale,oy+y*scale);};
        ImGui::InvisibleButton("##replaymap",area);
        draw->PushClipRect(p,{p.x+area.x,p.y+area.y},true);
        draw->AddRectFilled(xy(0,0),xy(clip.width,clip.height),IM_COL32(10,20,28,255));
        for(size_t i=0;i<clip.grid.size();++i) if(clip.grid[i]) {
            float x=float(i%clip.cols)*clip.cell,y=float(i/clip.cols)*clip.cell;
            draw->AddRectFilled(xy(x,y),xy(std::min(x+clip.cell,clip.width),std::min(y+clip.cell,clip.height)),IM_COL32(83,98,113,255));
        }
        for(auto& item:clip.FoodAt(tick))
            draw->AddCircleFilled(xy(item.X,item.Y),std::max(1.4f,2*scale),IM_COL32(67,205,112,255));
        for(int i=std::max(1,tick-180);i<=tick;++i) {
            auto& a=clip.frames[i-1];auto& b=clip.frames[i];
            if(std::abs(a.X-b.X)<clip.width/2 && std::abs(a.Y-b.Y)<clip.height/2)
                draw->AddLine(xy(a.X,a.Y),xy(b.X,b.Y),IM_COL32(61,210,240,175),2);
        }
        if(tick) {
            auto& a=clip.frames[tick-1];
            for(int i=0;i<7;++i) {
                float angle=a.Heading+(i-3)*.523598776f;
                float reach=clip.sight*(1-std::clamp(f.Inputs[4+i],0.f,1.f));
                draw->AddLine(xy(a.X,a.Y),xy(a.X+reach*std::cos(angle),a.Y+reach*std::sin(angle)),
                    f.Inputs[4+i]>.5f?IM_COL32(255,115,80,240):IM_COL32(120,195,245,155));
            }
        }
        float c=std::cos(f.Heading),s=std::sin(f.Heading);
        auto vertex=[&](float x,float y){return xy(f.X+x*c-y*s,f.Y+x*s+y*c);};
        draw->AddTriangleFilled(vertex(5,0),vertex(-5,3),vertex(-5,-3),IM_COL32(255,213,57,255));
        draw->AddCircle(xy(f.X,f.Y),std::max(9.f,7*scale),IM_COL32(255,215,82,205));
        draw->PopClipRect();
    }

    void Controls() {
        int end=int(clip.frames.size())-1;
        auto seek=[&](int n){tick=std::clamp(n,0,end);playing=false;partial=0;};
        ImGui::Separator();
        ImGui::Text("%s  |  World %u  |  #%u  |  Seed %u  |  %s at %.2fs",
            clip.key.independent?"Independent":"Standard",clip.key.world,clip.key.brain,clip.key.seed,
            clip.outcome==2?"Collision":clip.outcome==1?"Starvation":"Survived",end/60.);
        if(ImGui::Button(playing?"Pause replay":"Play replay")) {
            if(tick==end) seek(0);
            playing=!playing;
        }
        ImGui::SameLine();if(ImGui::Button("-1 frame")) seek(tick-1);
        ImGui::SameLine();if(ImGui::Button("+1 frame")) seek(tick+1);
        ImGui::SameLine();if(ImGui::Button("Last 5s")) seek(end-300);
        ImGui::SameLine();if(ImGui::Button("End")) seek(end);
        ImGui::SameLine();ImGui::Checkbox("Follow 4x",&zoom);
        ImGui::SameLine();ImGui::SetNextItemWidth(115);ImGui::SliderFloat("Speed",&rate,.1f,16.f,"%.1fx");
        if(playing) {
            partial+=ImGui::GetIO().DeltaTime*60*rate;
            int steps=int(partial);partial-=steps;tick=std::min(tick+steps,end);
            if(tick==end) playing=false;
        }
        ImGui::SetNextItemWidth(-110);
        if(ImGui::SliderInt("##tick",&tick,0,end,"Frame %d")) seek(tick);
        ImGui::SameLine();ImGui::Text("%.3f s",tick/60.);
        auto& f=clip.frames[tick];
        ImGui::Text("Energy %.1f   Speed %.1f   Good %d   Early %d   Turn %.2f   Accel %.2f   Eat %.2f",
                    f.Energy,f.Speed,f.GoodFoodCount,f.BadFoodCount,f.Outputs[0],f.Outputs[1],f.Outputs[2]);
        if(clip.outcome==2 && impact.cell>=0) {
            ImGui::Text("Impact speed %.1f -> %.1f   Cell %d   %s",impact.previous,impact.speed,impact.cell,
                        impact.vertex==0?"Nose":impact.vertex==1?"Rear +Y":"Rear -Y");
            if(impact.warning) {
                if(ImGui::Button("First matching ray")) seek(end-impact.warning+1);
                ImGui::SameLine();
                ImGui::Text("%.3fs warning at %.1f units   Ray %+d degrees",impact.warning/60.,impact.distance,30*(impact.ray-3));
            } else ImGui::TextDisabled("No matching ray in the last two seconds");
            ImGui::Text("Final 0.5s | Peak turn %.2f   Brake %.2f   Food signal %s   Both sides close %s",
                        impact.turn,impact.brake,impact.food?"yes":"no",impact.narrow?"yes":"no");
        }
        Map();
    }
public:
    bool panel=true,open=false;
    void Draw(Client& client) {
        auto bytes=client.TakeReplay();
        if(!bytes.empty()) {
            waiting=false;failed=!clip.Decode(bytes);
            if(!failed) {
                tick=0;partial=0;playing=false;impact={};
                if(clip.outcome==2) {
                    try { impact=Lab::AnalyseImpact(clip); }
                    catch(const std::exception&) { impact={}; }
                }
            }
        }
        if(waiting && (!client.IsConnected()||ImGui::GetTime()-started>90)) {waiting=false;failed=true;}
        if(panel) Panel(client);
        if(!open) return;
        ImGui::SetNextWindowSize({980,640},ImGuiCond_FirstUseEver);
        if(ImGui::Begin("Trial replay",&open)) {
            ImGui::SetNextItemWidth(110);ImGui::InputInt("World",&world);
            ImGui::SameLine();ImGui::SetNextItemWidth(115);ImGui::InputInt("Brain",&brain);
            ImGui::SameLine();ImGui::SetNextItemWidth(152);ImGui::InputInt("Seed",&seed);
            ImGui::SameLine();ImGui::Checkbox("Independent",&independent);
            ImGui::SameLine();
            ImGui::BeginDisabled(waiting||!client.IsConnected()||world<=0||brain<=0||seed<=0);
            if(ImGui::Button("Load")) {
                waiting=true;started=ImGui::GetTime();failed=false;playing=false;clip={};
                client.RequestReplay({uint32_t(world),uint32_t(brain),uint32_t(seed),uint32_t(independent)});
            }
            ImGui::EndDisabled();
            ImGui::TextDisabled("World 660 / #3103");
            for(int n:{731003,731005,731020}) {
                ImGui::SameLine();
                if(ImGui::Button(std::to_string(n).c_str())) {world=660;brain=3103;seed=n;independent=false;}
            }
            ImGui::TextDisabled("Standard world 430");
            for(int id:{1797,1224}) for(int n:{731013,731020}) {
                ImGui::SameLine();
                auto name="#"+std::to_string(id)+" / "+std::to_string(n);
                if(ImGui::Button(name.c_str())) {world=430;brain=id;seed=n;independent=false;}
            }
            if(waiting) ImGui::TextDisabled("Recording trial on server...");
            if(failed) ImGui::TextWrapped("Replay unavailable. Check the archived world, brain and seed, connection and server log.");
            if(!clip.frames.empty()) Controls();
            else if(!waiting&&!failed) ImGui::TextWrapped("Pick an archived trial and press Load. Replay controls only affect this window.");
        }
        ImGui::End();
    }
};
