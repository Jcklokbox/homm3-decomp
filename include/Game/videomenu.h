#ifndef HOMM3_VIDEOMENU_H
#define HOMM3_VIDEOMENU_H

#include "videomenulayout.h"
#include "window.h"

// A native full-screen menu with a moving video backdrop. Layout data chooses
// stock DEF buttons and optional PCX artwork; the engine keeps ownership of
// localization, input/hotkeys, hover frames, and rendering. Subclasses only
// provide their page and any genuinely page-specific lifecycle hook.
class TNativeVideoMenu : public heroWindow {
public:
    explicit TNativeVideoMenu(videomenulayout::Page page);
    ~TNativeVideoMenu() override;
    using heroWindow::DoModal;
    void DoModal();
    i32 handle_message(message& msg) override;
    const videomenulayout::Page& Layout() const { return m_page; }

protected:
    // Main menu only: an optional command before the normal message loop
    // (the original once-per-process disk-space check).
    virtual std::optional<i32> BeforeMenuMessage() { return std::nullopt; }

private:
    const videomenulayout::Page m_page;
    videomenulayout::Hover m_hover;
    const char* HelpText(const videomenulayout::Item& item) const;
    bool Accept(const videomenulayout::Item& item);
    void RefreshVideoWidgets();
    static i32 DirectButtonHandler(message& msg);
};

#endif
