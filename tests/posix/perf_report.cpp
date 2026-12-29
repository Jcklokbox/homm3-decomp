// Checks private-free bounded timing aggregation without a game or GPU.
#include "../../src/Platform/Sdl3/PerfReport.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main()
{
    using namespace platform::window;
    PerfSamples sample;
    sample.add(1000000);sample.add(2000000);sample.add(20000000);
    if (sample.count!=3 || sample.percentile(50)!=2 || sample.percentile(95)!=20)
        return 1;
    const auto path=std::filesystem::temp_directory_path()/"homm3-perf-report-test.txt";
    PerfReport perf;
    perf.open(path.string());
    constexpr std::uint64_t s=1000000000, ms=1000000;
    perf.context("synthetic renderer\n",s);
    for (unsigned i=0;i<30;++i) {
        const auto when=s+i*6*s;
        perf.motion(when+ms,when+2*ms);
        perf.cursorRendered();
        perf.mapDraw(when+2*ms,when+4*ms,75);
        perf.frame(when+4*ms,when+5*ms,when+8*ms,100);
    }
    perf.finish(181*s);
    std::ifstream f(path);
    const std::string contents((std::istreambuf_iterator<char>(f)),{});
    f.close();std::filesystem::remove(path);
    if (contents.empty() || contents.size()>24000 ||
        contents.find("last map zoom=75%")==std::string::npos ||
        contents.find("avg 7.00")==std::string::npos ||
        contents.find("mean filtered pixels=100")==std::string::npos ||
        contents.find("synthetic renderer")==std::string::npos ||
        contents.find("0.0-6.0s")!=std::string::npos)
        return 2;
    std::cout<<"bounded aggregate timing report passed\n";
    return 0;
}
