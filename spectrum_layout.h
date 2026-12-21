#pragma once

// All coordinates are local to the native panadapter. A glyph image is 22 px
// high, including transparent padding and its outline. Leave two pixels clear
// above the waterfall separator. Never move a callsign to a different frequency.
struct SpectrumLayout {
    int limit;
    int bottom;
    int rows;

    static constexpr int top=23, glyphHeight=22, gap=2;
    static SpectrumLayout forPane(bool dual,int height,int waterfallPercent) {
        const int limit=dual?12:25;
        if(height<=0 || waterfallPercent<0 || waterfallPercent>100) return {limit,0,0};
        const int bottom=height*(100-waterfallPercent)/100;
        const int spacing=dual?19:18;
        int rows=0;
        while(rows<(dual?3:5) && top+rows*spacing+glyphHeight+gap<=bottom) ++rows;
        return {limit,bottom,rows};
    }
    // Input is newest first. Only draw the prefix that fits.
    int perRow() const { return limit==12?4:5; }
    int capacity() const { return rows*perRow(); }
    int y(int rank) const { return top+(rank/perRow())*(limit==12?19:18); }
    // Spread the synthetic spots across the pane, independent of available height.
    int testSlot(int rank) const {
        int stride=limit/perRow();
        return (rank%perRow())*stride+(2*(rank/perRow()))%stride;
    }
    int testBrightness(int rank) const { return 255-23*(5*rank/limit); }
};
