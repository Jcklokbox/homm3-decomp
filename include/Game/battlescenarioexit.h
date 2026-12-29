#ifndef HOMM3_BATTLESCENARIOEXIT_H
#define HOMM3_BATTLESCENARIOEXIT_H

#include "fixed_ints.h"

namespace battleexit {

// An explicit session transition is not a combat outcome. It must leave
// the whole current scenario, not pretend that either army lost.
enum class Action { Load, Restart, MainMenu };

struct Context {
    bool inBattle, offlineSinglePlayer, interactive, hasControl, idle, replay;
};
constexpr bool allowed(Context c)
{
    return c.inBattle && c.offlineSinglePlayer && c.interactive
        && c.hasControl && c.idle && !c.replay;
}

struct Request {
    Action action;
};

// An explicit scene replacement has no intermediate destination. Keep the
// departure policy alive through nested manager cleanup, then wait for the
// first complete destination picture. Ordinary calls and errors never enter
// this lifecycle.
struct Handoff {
    enum class Phase { Idle, Departing, AwaitingDestination };
    Phase phase=Phase::Idle;
    bool departing() const { return phase==Phase::Departing; }
    bool awaitingDestination() const { return phase==Phase::AwaitingDestination; }
    bool begin(Action action,Context context) {
        if(phase!=Phase::Idle || !allowed(context)) return false;
        switch(action) {
        case Action::Load: case Action::Restart: case Action::MainMenu:
            phase=Phase::Departing; return true;
        }
        return false;
    }
    bool cleanupComplete() {
        if(!departing()) return false;
        phase=Phase::AwaitingDestination; return true;
    }
    bool destinationReady() {
        if(!awaitingDestination()) return false;
        phase=Phase::Idle; return true;
    }
};
inline Handoff handoff;


inline void raise(Action action, Context context)
{
    if (!allowed(context)) return;
    switch (action) {
    case Action::Load:
    case Action::Restart:
    case Action::MainMenu:
        throw Request{action};
    }
}

// The outer adventure-session boundary, after all nested combat and event
// frames have unwound. No other exception is converted into a menu action.
template<class Run, class OnExit>
void runScenario(Run run, OnExit onExit)
{
    try {
        run();
    } catch (const Request& request) {
        onExit(request.action);
    }
}

} // namespace battleexit

// UI checks this before enabling the three commands; the request rechecks
// after closing the confirmation/Options dialog. Only offline single-player
// interactive combat can abandon its scenario.
bool CanExitBattleScenario();
void RequestBattleScenarioExit(i32 mainMenuCommand);

#endif
