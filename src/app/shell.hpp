#pragma once
// The application shell (phase 2.3, docs/reports/gui/PHASE_2_3_REPORT.md): which scene is shown and what is open over
// it, as one state with explicit transitions. Pure logic, no SDL: Application asks it what to draw, what takes the
// input and whether the simulation may run, and tests/test_shell.cpp checks every transition.
//
//   MainMenu ─ Options / Load / Scenarios / Encyclopedia / Credits / QuitConfirm   (pages over the menu)
//   Start                                                                  (new game: the nation of the scenario chosen)
//   Game ─ Pause ─ Options / Save / Load / AbandonConfirm                  (layers over the running game)
//   Game ─ QuickLoadConfirm                                                (F9, phase 2.13)
//
// Back closes the topmost page and returns to where it was opened from: Options opened from the pause goes back to
// the pause, not to the main menu. The simulation runs only in the game with nothing open over it.

#include <optional>
#include <string>
#include <vector>

namespace aeternum::app {

enum class Scene { Menu, Start, Map };
enum class Page { Options, Load, Encyclopedia, Credits, QuitConfirm, Pause, AbandonConfirm, Scenarios, Save, QuickLoadConfirm };

class Shell {
public:
    [[nodiscard]] Scene scene() const { return scene_; }
    [[nodiscard]] const std::vector<Page>& pages() const { return pages_; }
    [[nodiscard]] std::optional<Page> top() const;
    [[nodiscard]] bool is_open(Page p) const;
    [[nodiscard]] bool game_in_progress() const { return game_; }
    // The calendar advances: the game is shown and nothing is open over it.
    [[nodiscard]] bool simulation_runs() const { return scene_ == Scene::Map && pages_.empty(); }
    [[nodiscard]] bool quit_requested() const { return quit_; }

    // A scene: what was open over the previous one is closed.
    void enter(Scene s);
    // A game started or loaded: the game scene, the calendar free to run.
    void start_game();
    void set_game_in_progress(bool v) { game_ = v; }
    // Opens a page where it belongs; false (and nothing changes) where it does not: the pause only over a game, the
    // abandon question only over the pause, the menu's pages only over the menu, Options over the menu or the pause.
    bool open(Page p);
    // Esc, "Indietro": closes the topmost page. With nothing open, on the menu it asks before quitting, in the game it
    // opens the pause. Returns false only when there was nothing to do (the start screen handles its own Esc).
    bool back();
    // Closes the pause and everything over it: the game goes on from where it stopped.
    void resume();
    // The abandon question answered yes: the game ends, the main menu is shown; saves are not touched.
    void abandon();
    // The quit question answered yes.
    void confirm_quit() { quit_ = is_open(Page::QuitConfirm); }
    // "menu > opzioni", "partita > pausa > opzioni": for logs and scripts.
    [[nodiscard]] std::string describe() const;

private:
    Scene scene_ = Scene::Menu;
    std::vector<Page> pages_;
    bool game_ = false, quit_ = false;
};

[[nodiscard]] const char* page_name(Page p);  // "opzioni", "pausa", ...

}  // namespace aeternum::app
