#include "spectrum_layout.h"
#include <cassert>
#include <cstdio>

int main(){
    using L=SpectrumLayout;
    for(int dual=0;dual<=1;++dual){
        auto full=L::forPane(dual,274,50);
        assert(full.capacity()==(dual?12:25));
        assert(L::forPane(dual,132,50).capacity()==(dual?8:10));
        assert(!L::forPane(dual,274,-1).capacity());
        assert(!L::forPane(dual,274,101).capacity());
        for(int h=1;h<=600;++h){
            int previous=full.limit;
            for(int wf=0;wf<=100;++wf){
                auto l=L::forPane(dual,h,wf);
                assert(l.capacity()<=previous);
                previous=l.capacity();
                bool used[25]={};
                for(int rank=0;rank<l.limit;++rank){
                    int slot=l.testSlot(rank);
                    assert(slot>=0 && slot<l.limit && !used[slot]);
                    used[slot]=true;
                    assert(slot==full.testSlot(rank));
                    assert(!rank || l.testBrightness(rank)<=l.testBrightness(rank-1));
                    assert((rank<l.capacity())==((l.y(rank)+24)*100<=h*(100-wf)));
                }
            }
        }
    }
    puts("PASS: 121200 single and dual layouts, newest first, stable frequency slots");
}
