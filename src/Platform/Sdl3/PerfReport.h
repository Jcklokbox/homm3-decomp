// Opt-in timing summary. No input coordinates, keys, usernames or game data
// are recorded. Bounded history of aggregate timing windows.
#ifndef HOMM3_PERF_REPORT_H
#define HOMM3_PERF_REPORT_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>
#include <utility>

namespace platform::window {

struct PerfSamples {
    static constexpr unsigned maxBin = 1000;
    std::array<unsigned, maxBin+1> bins{};
    unsigned count = 0;
    std::uint64_t total = 0, longest = 0;
    void add(std::uint64_t ns)
    {
        ++bins[std::min<std::uint64_t>(maxBin, (ns+500000)/1000000)];
        ++count;
        total += ns;
        longest = std::max(longest, ns);
    }
    unsigned percentile(unsigned fraction) const
    {
        unsigned seen = 0, needed = (count*fraction + 99)/100;
        for (unsigned i=0; i<=maxBin; ++i)
            if ((seen+=bins[i]) >= needed) return i;
        return maxBin;
    }
    std::string summary() const
    {
        if (!count) return "-";
        char result[120];
        std::snprintf(result,sizeof(result),"%u samples avg %.2f p50 %u p95 %u max %.2f ms",
                      count,total/(count*1000000.0),percentile(50),percentile(95),longest/1000000.0);
        return result;
    }
};

class PerfReport {
    static constexpr std::uint64_t kSpan = 5000000000ULL;
    std::string path, metadata;
    std::deque<std::string> rows;
    std::uint64_t origin=0, start=0, previousFrame=0, latestMove=0, cursorReady=0;
    PerfSamples intervals, submit, swap, map, pump, cursor;
    unsigned frames=0, cursorDraws=0, filtered=0, copied=0;
    std::uint64_t filteredPixels=0;
    int zoom=100;
    void write() const
    {
        if (path.empty()) return;
        if (auto* f=std::fopen(path.c_str(),"w")) {
            std::fputs("HoMM3 performance summary (last 120 seconds, 5-second buckets)\n"
                       "Frames are dirty presents, not a constant-rate FPS benchmark. Idle lowers their count.\n"
                       "Submit and swap are CPU-observed wall times; no glFinish, GPU timer or display-photon measurement.\n"
                       "Cursor latency: latest sampled SDL motion -> completed software-cursor present.\n"
                       "p50/p95 rounded to ms; values above 1000 ms share the final histogram bin.\n",f);
            std::fputs(metadata.c_str(),f);
            for (const auto& row:rows) std::fputs(row.c_str(),f);
            std::fclose(f);
        }
    }
public:
    bool enabled() const { return !path.empty(); }
    void open(std::string filename)
    {
        if (filename.empty()) return;
        *this = PerfReport{};
        path = std::move(filename);
    }
    void context(std::string value, std::uint64_t now)
    {
        if (value==metadata) return;
        if (!metadata.empty()) checkpoint(now);
        metadata=std::move(value);
    }
    void prepare(std::uint64_t now)
    {
        if (!origin) origin=start=now;
    }
    void motion(std::uint64_t stamp, std::uint64_t now)
    {
        if (!enabled() || !stamp || stamp>now) return;
        prepare(now);
        pump.add(now-stamp);
        latestMove=stamp;
    }
    void cursorRendered()
    {
        if (!enabled()) return;
        ++cursorDraws;
        if (latestMove) {
            cursorReady=latestMove;
            latestMove=0;
        }
    }
    void mapDraw(std::uint64_t begin,std::uint64_t end,int level)
    {
        if (!enabled() || !begin || end<begin) return;
        prepare(end);
        map.add(end-begin); zoom=level;
    }
    void frame(std::uint64_t before,std::uint64_t submitted,std::uint64_t shown,int pixels=-1)
    {
        if (!enabled() || shown<submitted || submitted<before) return;
        prepare(before);
        if (previousFrame && shown>=previousFrame) intervals.add(shown-previousFrame);
        previousFrame=shown;
        ++frames;
        submit.add(submitted-before); swap.add(shown-submitted);
        if (cursorReady && shown>=cursorReady) {cursor.add(shown-cursorReady);cursorReady=0;}
        if (pixels==0) ++copied;
        else if (pixels>0) {++filtered; filteredPixels+=static_cast<unsigned>(pixels);}
        if (shown-start>=kSpan) checkpoint(shown);
    }
    void checkpoint(std::uint64_t now)
    {
        if (!enabled() || !origin || now<start || (!frames && !pump.count && !map.count)) return;
        char title[220];
        std::snprintf(title,sizeof(title),"\n%0.1f-%0.1fs: frames=%u (%.1f updates/s), cursor draws=%u, last map zoom=%d%%, FSR filtered frames=%u copy-only frames=%u mean filtered pixels=%.0f\n",
                      (start-origin)/1e9,(now-origin)/1e9,frames,
                      frames*1e9/std::max<std::uint64_t>(1,now-start),cursorDraws,zoom,filtered,copied,filtered?static_cast<double>(filteredPixels)/filtered:0.0);
        rows.emplace_back(std::string(title)+metadata+" frame interval: "+intervals.summary()+"\n submit: "+submit.summary()+
                          "\n present: "+swap.summary()+"\n map draw: "+map.summary()+"\n SDL motion queue: "+pump.summary()+
                          "\n cursor-to-present: "+cursor.summary()+"\n");
        if(rows.size()>24) rows.pop_front();
        start=now;frames=cursorDraws=filtered=copied=0;filteredPixels=0;
        intervals={};submit={};swap={};map={};pump={};cursor={};
        write();
    }
    void finish(std::uint64_t now)
    {
        if (!enabled()) return;
        checkpoint(now);write();path.clear();
    }
};

} // namespace platform::window
#endif
