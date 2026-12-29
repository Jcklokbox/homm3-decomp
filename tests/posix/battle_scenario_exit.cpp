// The production outer scenario boundary is exercised without proprietary
// maps or sprites. Simulate nested ownership, not a fake combat result.
#include "Game/battlescenarioexit.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <vector>

namespace {
using namespace battleexit;
void check(bool ok, const char* reason)
{
    if (!ok) { std::fprintf(stderr, "battle scenario exit: %s\n", reason); std::exit(1); }
}
struct Scope {
    std::vector<int>& trace;
    int id;
    ~Scope() { trace.push_back(id); }
};
constexpr std::array<Action,3> actions = {Action::Load,Action::Restart,Action::MainMenu};
constexpr Context safe{true,true,true,true,true,false};

void gates()
{
    for (unsigned mask=0;mask<64;++mask) {
        Context c{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8),
                  bool(mask&16),bool(mask&32)};
        const bool expected=mask==31;
        check(allowed(c)==expected,"only stable offline single-player combat can exit");
        for (const Action action:actions) {
            bool caught=false;
            runScenario([&]{ raise(action,c); },[&](Action a){
                check(a==action,"transition action preserved");
                caught=true;
            });
            check(caught==expected,"every action rechecks all context conditions");
        }
    }
    bool caught=false;
    runScenario([&]{ raise(static_cast<Action>(99),safe); },[&](Action){ caught=true; });
    check(!caught,"unsupported command cannot terminate a scenario");
}

void unwind()
{
    for (Action action:actions) {
        std::vector<int> trace;
        int outcomes=0, transitions=0, sessionCleanup=0;
        Handoff scene;
        check(!scene.destinationReady()&&!scene.cleanupComplete(),"idle cannot publish a scene");
        runScenario([&] {
            Scope adventure{trace,3};
            {
                Scope event{trace,2};
                {
                    Scope combat{trace,1};
                    check(scene.begin(action,safe)&&scene.departing(),"handoff begins before unwinding");
                    check(!scene.destinationReady(),"cannot publish during departure");
                    raise(action,safe);
                    ++outcomes;
                }
                ++outcomes;
            }
            ++outcomes;
        },[&](Action received) {
            check(received==action,"correct top-level transition");
            check(trace==std::vector<int>({1,2,3}),"nested owners released before outer transition");
            check(outcomes==0,"aborted battle never returns a winner or continues the map event");
            check(scene.departing()&&!scene.destinationReady(),"outer boundary still owns departure");
            ++transitions;
        });
        ++sessionCleanup;
        check(scene.cleanupComplete()&&scene.awaitingDestination(),"no resumed old scene after cleanup");
        check(scene.destinationReady()&&!scene.destinationReady(),"only one ready destination publication");
        check(transitions==1 && sessionCleanup==1,"one normal session teardown after the transition");
    }
    int ordinary=0;
    runScenario([&]{++ordinary;},[&](Action){check(false,"normal game end not treated as abort");});
    check(ordinary==1,"normal scenario runs unchanged");
    bool failure=false;
    try {
        runScenario([]{throw std::runtime_error("ordinary error");},
            [](Action){check(false,"unrelated exception not a menu transition");});
    } catch (const std::runtime_error&) { failure=true; }
    check(failure,"ordinary errors propagate");
}
}
int main()
{
    gates(); unwind();
    std::puts("Battle scenario exit: 64 contexts x 3 commands, typed unwinding and ordinary path passed");
}
