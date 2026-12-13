#include <windows.h>
#include "atmosphere.hpp"
#include <iostream>
#include <stdexcept>

using namespace kilroy;
static unsigned checks;
static void require(bool ok,const char* label){
    if(!ok)throw std::runtime_error(label);
    ++checks;
}
int main(){
    WindSettings s;
    s.curve.cooperate=1;
    for(int pace:{1,2}){
        s.curve.pace=pace;
        const uint64_t hold=pace==1?500:1250;
        for(unsigned delay=0;delay<100;++delay)for(unsigned endDelay=0;endDelay<100;++endDelay){
            Front f;
            f.resolve(s,true,{100,32},100);
            for(uint64_t elapsed=0;elapsed<hold;elapsed+=250){
                const auto at=350+elapsed;
                auto r=f.resolve(s,true,{at,1},at+delay);
                require(!r.bypass && r.target==s.calm,"held until confirmed");
                require(f.resolve(s,true,{at,1},at+210).target==s.calm,"repeated poll");
            }
            const auto end=350+hold;
            auto r=f.resolve(s,true,{end,1},end+endDelay);
            require(!r.bypass && r.target==adaptive_target(Weather::Rain,s.calm),"no extra tick");
            require(f.resolve(s,true,{end+250,65},end+269).target==1,"storm immediate");
            require(f.resolve(s,true,{end+500,32,true,true,1},end+510).bypass,"yield now");
            require(f.resolve(s,true,{end+750,32},end+751).target==s.calm,"no old storm");
        }
        Front f;
        f.resolve(s,true,{100,32},100);
        f.resolve(s,true,{350,1},356);
        require(f.resolve(s,true,{349+hold,1},350+hold).target==s.calm,"one ms early");
        require(f.resolve(s,true,{349+hold,1},351+hold).target==s.calm,"silent reader");
        require(f.resolve(s,true,{350+hold,1},352+hold).target>s.calm,"exact boundary");
        f.resolve(s,true,{2000,32},2010);
        f.resolve(s,true,{2250,8},2260);
        require(f.resolve(s,true,{2250+hold-1,8},2260+hold).target==adaptive_target(Weather::Rain,s.calm),"new candidate restarts hold");
        require(f.resolve(s,true,{2250+hold,8},2261+hold).target==adaptive_target(Weather::Fog,s.calm),"fog after rain");
        for(auto cmd:{Response{1,false},Response{.15f,false}}){
            float value=.62f;
            for(int i=0;i<1000;++i){
                const float next=advance(value,cmd,(i%4+1)*.011,pace);
                require(valid_factor(next) && std::abs(next-cmd.target)<=std::abs(value-cmd.target)
                        && (next-cmd.target)*(value-cmd.target)>=0,"no overshoot");
                value=next;
            }
        }
    }
    std::cout<<"PASS "<<checks<<" cadence and smoothing checks, 20000 delay pairs\n";
}
