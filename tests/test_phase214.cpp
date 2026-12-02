// GUI phase 2.14 (docs/reports/gui/PHASE_2_14_*.md): the sound without a device (WAV clips, the mixer, the list of
// cues), the text field's editing (caret, selection, clipboard), the animations of the components and reduced motion,
// the audio preferences. No OpenGL, no audio device: what runs on the device's thread is Mixer::mix, called here.

#include <gtest/gtest.h>

#include <cmath>
#include <cstring>
#include <memory>

#include <nlohmann/json.hpp>

#include "app/preferences.hpp"
#include "audio/audio.hpp"
#include "test_support.hpp"
#include "ui/components.hpp"

using namespace aeternum;

namespace {

// A WAV of `frames` frames, PCM 16-bit or float 32.
std::string wav(int channels, int rate, int bits, int format, const std::vector<float>& samples) {
    std::string data;
    for (const float v : samples) {
        if (format == 3) {
            char b[4];
            std::memcpy(b, &v, 4);
            data.append(b, 4);
        } else if (bits == 16) {
            const auto s = static_cast<std::int16_t>(std::lround(v * 32767.0f));
            data.push_back(static_cast<char>(s & 0xFF));
            data.push_back(static_cast<char>((s >> 8) & 0xFF));
        } else {
            data.push_back(static_cast<char>(static_cast<unsigned char>(std::lround(v * 127.0f) + 128)));
        }
    }
    const auto u32 = [](std::uint32_t v) { return std::string{static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF), static_cast<char>((v >> 16) & 0xFF), static_cast<char>(v >> 24)}; };
    const auto u16 = [](std::uint16_t v) { return std::string{static_cast<char>(v & 0xFF), static_cast<char>(v >> 8)}; };
    const std::uint16_t align = static_cast<std::uint16_t>(channels * bits / 8);
    std::string fmt = u16(static_cast<std::uint16_t>(format)) + u16(static_cast<std::uint16_t>(channels)) + u32(static_cast<std::uint32_t>(rate)) +
                      u32(static_cast<std::uint32_t>(rate) * align) + u16(align) + u16(static_cast<std::uint16_t>(bits));
    std::string body = "WAVE" + std::string("fmt ") + u32(16) + fmt + "data" + u32(static_cast<std::uint32_t>(data.size())) + data;
    return "RIFF" + u32(static_cast<std::uint32_t>(body.size())) + body;
}

std::shared_ptr<const audio::Clip> constant_clip(float value, std::size_t frames) {
    auto c = std::make_shared<audio::Clip>();
    c->samples.assign(frames * audio::kChannels, value);
    return c;
}

}  // namespace

// --- WAV -------------------------------------------------------------------------------------------------------------

TEST(Audio214, WavFormatsBecomeStereoFloatAtTheDeviceRate) {
    std::string error;
    // 16-bit mono at 48 kHz: duplicated on both channels.
    auto a = audio::decode_wav(wav(1, 48000, 16, 1, {0.5f, -0.5f, 0.25f}), error);
    ASSERT_TRUE(a) << error;
    ASSERT_EQ(a->frames(), 3u);
    EXPECT_NEAR(a->samples[0], 0.5f, 1e-3f);
    EXPECT_NEAR(a->samples[1], 0.5f, 1e-3f);
    EXPECT_NEAR(a->samples[2], -0.5f, 1e-3f);
    // Float 32 stereo.
    auto b = audio::decode_wav(wav(2, 48000, 32, 3, {0.1f, -0.2f, 0.3f, -0.4f}), error);
    ASSERT_TRUE(b) << error;
    ASSERT_EQ(b->frames(), 2u);
    EXPECT_FLOAT_EQ(b->samples[3], -0.4f);
    // 8-bit at 24 kHz: resampled to 48 kHz once, when loaded (twice the frames, less one).
    auto c = audio::decode_wav(wav(1, 24000, 8, 1, {0.0f, 0.5f, 1.0f, 0.5f}), error);
    ASSERT_TRUE(c) << error;
    EXPECT_EQ(c->frames(), 7u);
    EXPECT_NEAR(c->samples[2], 0.25f, 0.02f) << "linear between the two first samples";
}

TEST(Audio214, BadFilesSayWhyAndNeverThrow) {
    std::string error;
    EXPECT_FALSE(audio::decode_wav("", error));
    EXPECT_EQ(error, "non è un file WAV");
    EXPECT_FALSE(audio::decode_wav("RIFF0000WAVEfmt ", error));
    std::string w = wav(1, 48000, 16, 1, {0.1f, 0.2f});
    EXPECT_FALSE(audio::decode_wav(w.substr(0, w.size() - 3), error)) << "data chunk cut short";
    EXPECT_NE(error.find("troncato"), std::string::npos) << error;
    EXPECT_FALSE(audio::decode_wav(wav(6, 48000, 16, 1, std::vector<float>(12, 0.0f)), error));
    EXPECT_NE(error.find("canali"), std::string::npos) << error;
    EXPECT_FALSE(audio::decode_wav(wav(1, 48000, 16, 2, {0.1f}), error)) << "ADPCM";
    EXPECT_NE(error.find("formato non supportato"), std::string::npos) << error;
    EXPECT_FALSE(audio::load_wav(test::source_dir() / "assets/audio/ui/nessuno.wav", error));
    EXPECT_EQ(error, "file mancante");
}

TEST(Audio214, TheProjectsSoundsLoadAndEveryCueHasItsFile) {
    std::vector<std::string> errors;
    const auto cues = audio::load_cues(test::source_dir() / "data/audio/sounds.json", errors);
    EXPECT_TRUE(errors.empty()) << errors.front();
    EXPECT_EQ(cues.size(), 12u);
    for (const audio::Cue& c : cues) {
        std::string error;
        const auto clip = audio::load_wav(test::source_dir() / c.file, error);
        ASSERT_TRUE(clip) << c.id << ": " << error;
        EXPECT_GT(clip->seconds(), 0.03) << c.id;
        EXPECT_LT(clip->seconds(), 1.5) << c.id << ": short sounds only";
        float peak = 0;
        for (const float v : clip->samples) peak = std::max(peak, std::fabs(v));
        EXPECT_LE(peak, 0.51f) << c.id << ": headroom";
        EXPECT_GT(peak, 0.1f) << c.id;
        EXPECT_FALSE(c.description.empty()) << c.id;
    }
}

// --- the mixer --------------------------------------------------------------------------------------------------------

TEST(Audio214, VolumesMultiplyAndMuteSilences) {
    audio::Volumes v;
    v.master = 0.5f;
    v.bus = {0.2f, 0.8f, 1.0f, 0.4f};
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Ui), 0.4f);
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Music), 0.1f);
    v.mute_effects = true;
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Ui), 0.0f);
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Game), 0.0f);
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Ambient), 0.0f);
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Music), 0.1f) << "effects only";
    v.mute_effects = false, v.mute_music = true;
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Music), 0.0f);
    v.mute = true;
    EXPECT_FLOAT_EQ(audio::bus_gain(v, audio::Bus::Game), 0.0f);
}

TEST(Audio214, TheMixerSumsVoicesWithTheirGainsAndClamps) {
    audio::Mixer m;
    audio::Volumes v;
    v.master = 1.0f;
    v.bus = {1.0f, 0.5f, 1.0f, 1.0f};
    m.set_volumes(v);
    auto a = constant_clip(0.4f, 100), b = constant_clip(0.4f, 50);
    EXPECT_TRUE(m.play(a, audio::Bus::Ui));
    EXPECT_TRUE(m.play(b, audio::Bus::Game));
    std::vector<float> out(64 * 2);
    m.mix(out.data(), 64);
    EXPECT_NEAR(out[0], 0.4f * 0.5f + 0.4f, 1e-6f);
    EXPECT_NEAR(out[2 * 60], 0.4f * 0.5f, 1e-6f) << "b ended at frame 50";
    EXPECT_EQ(m.active_voices(), 1u);
    m.mix(out.data(), 64);
    EXPECT_EQ(m.active_voices(), 0u) << "a ended at frame 100";
    EXPECT_NEAR(out[2 * 40], 0.0f, 1e-6f);
    // Many loud voices: never past full scale.
    for (int i = 0; i < 6; ++i) (void)m.play(constant_clip(0.9f, 10), audio::Bus::Game);
    m.mix(out.data(), 8);
    for (std::size_t i = 0; i < 16; ++i) EXPECT_LE(out[i], 1.0f);
}

TEST(Audio214, RepeatsAreSoberAndVoicesAreLimited) {
    audio::Mixer m;
    auto click = constant_clip(0.1f, 24000);
    EXPECT_TRUE(m.play(click, audio::Bus::Ui));
    EXPECT_FALSE(m.play(click, audio::Bus::Ui)) << "the same sound again within 60 ms: not started";
    std::vector<float> out(4000 * 2);
    m.mix(out.data(), 4000);  // 83 ms later
    EXPECT_TRUE(m.play(click, audio::Bus::Ui));
    for (std::size_t i = 0; i < audio::Mixer::kVoices + 4; ++i) (void)m.play(constant_clip(0.01f, 1000), audio::Bus::Game);
    EXPECT_EQ(m.active_voices(), audio::Mixer::kVoices) << "the oldest voices give way";
    m.stop(audio::Bus::Game);
    EXPECT_EQ(m.active_voices(), 0u) << "the two clicks were the oldest: they gave way first";
    m.stop_all();
    EXPECT_EQ(m.active_voices(), 0u);
    EXPECT_FALSE(m.play(nullptr, audio::Bus::Ui));
}

TEST(Audio214, MutedVoicesRunOnSilentlyAndThePlaylistLoops) {
    audio::Mixer m;
    audio::Volumes v;
    v.mute = true;
    m.set_volumes(v);
    (void)m.play(constant_clip(0.5f, 100), audio::Bus::Ui);
    std::vector<float> out(60 * 2);
    m.mix(out.data(), 60);
    EXPECT_FLOAT_EQ(out[0], 0.0f);
    v.mute = false;
    m.set_volumes(v);
    m.mix(out.data(), 60);
    EXPECT_GT(out[0], 0.0f) << "unmuted, it goes on from where it is";
    EXPECT_EQ(m.active_voices(), 0u) << "and ended at frame 100, not restarted";
    m.set_playlist({constant_clip(0.2f, 10), constant_clip(0.3f, 10)});
    EXPECT_EQ(m.playlist_size(), 2u);
    std::vector<float> o(10 * 2);
    m.mix(o.data(), 10);
    EXPECT_NEAR(o[0], 0.2f * audio::bus_gain(v, audio::Bus::Music), 1e-6f);
    m.mix(o.data(), 10);
    EXPECT_NEAR(o[0], 0.3f * audio::bus_gain(v, audio::Bus::Music), 1e-6f) << "the second track";
    m.mix(o.data(), 10);
    EXPECT_NEAR(o[0], 0.2f * audio::bus_gain(v, audio::Bus::Music), 1e-6f) << "then the first again";
    m.set_playlist({});
    m.mix(o.data(), 10);
    EXPECT_EQ(m.active_voices(), 0u) << "no music without tracks";
}

TEST(Audio214, CueListRefusesBadEntriesAndKeepsTheOthers) {
    const auto dir = test::temp_dir("audio214");
    test::write_file(dir / "cues.json",
                     R"({"cues":[{"id":"a","file":"x.wav","bus":"ui"},{"id":"","file":"y.wav","bus":"ui"},{"id":"c","file":"z.wav","bus":"nowhere"}]})");
    std::vector<std::string> errors;
    const auto cues = audio::load_cues(dir / "cues.json", errors);
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0].id, "a");
    EXPECT_EQ(errors.size(), 2u);
    errors.clear();
    EXPECT_TRUE(audio::load_cues(dir / "missing.json", errors).empty());
    EXPECT_EQ(errors.size(), 1u);
}

// --- preferences ----------------------------------------------------------------------------------------------------------

TEST(Audio214, AudioPreferencesRoundTripAndBadValuesFallBack) {
    app::Preferences p;
    p.volume_master = 30, p.volume_music = 0, p.mute_effects = true;
    std::vector<std::string> warnings;
    const app::Preferences back = app::preferences_from_json(app::to_json(p), warnings);
    EXPECT_TRUE(warnings.empty());
    EXPECT_EQ(back, p);
    nlohmann::json j = app::to_json(p);
    j["audio"]["ui"] = 140;
    j["audio"]["mute"] = "si";
    const app::Preferences bad = app::preferences_from_json(j, warnings);
    EXPECT_EQ(bad.volume_ui, app::Preferences{}.volume_ui);
    EXPECT_EQ(bad.mute, false);
    EXPECT_EQ(bad.volume_master, 30) << "the others are kept";
    EXPECT_EQ(warnings.size(), 2u);
    nlohmann::json old = app::to_json(p);
    old.erase("audio");  // a file of before 2.14
    warnings.clear();
    EXPECT_EQ(app::preferences_from_json(old, warnings).volume_master, app::Preferences{}.volume_master);
    EXPECT_TRUE(warnings.empty()) << "a missing section is not an error";
}

// --- the text field and the animations ------------------------------------------------------------------------------------

namespace {
struct Bench214 {
    ui::Theme theme;
    ui::Fonts fonts;
    std::unique_ptr<ui::Context> ctx;
    ui::RecordingCanvas canvas;
    double t = 10.0;
    std::string value, clipboard;
    Bench214() {
        EXPECT_EQ(theme.load(test::source_dir() / "assets/ui/theme/tokens.json"), "");
        EXPECT_EQ(fonts.load(theme, test::source_dir()), "");
        ctx = std::make_unique<ui::Context>(theme, fonts, nullptr);
        ctx->get_clipboard = [this] { return clipboard; };
        ctx->set_clipboard = [this](const std::string& s) { clipboard = s; };
    }
    void frame(const std::function<void(ui::Context&)>& extra = {}) {
        ctx->begin_frame(1280, 720, 1.0f, t);
        ui::TextFieldOptions o;
        o.max_chars = 20;
        (void)ui::text_field(*ctx, "f", ui::Rect{100, 100, 300, 38}, value, o);
        if (extra) extra(*ctx);
        canvas = ui::RecordingCanvas{};
        ctx->end_frame(canvas);
        t += 1.0 / 60.0;
    }
    void key(ui::Key k, bool shift = false) {
        ui::Event e{ui::Event::Type::KeyDown};
        e.key = k;
        e.shift = shift;
        (void)ctx->handle(e);
        frame();
    }
    void type(const std::string& s) {
        ui::Event e{ui::Event::Type::TextInput};
        e.text = s;
        (void)ctx->handle(e);
        frame();
    }
    void focus() {
        frame();
        (void)ctx->handle(ui::Event{ui::Event::Type::MouseDown, 390, 119});
        (void)ctx->handle(ui::Event{ui::Event::Type::MouseUp, 390, 119});
        frame();
    }
};
}  // namespace

TEST(TextField214, CaretMovesAndEditsInTheMiddle) {
    Bench214 b;
    b.value = "Venezia";
    b.focus();  // a click right of the text: the caret at the end
    b.key(ui::Key::Home);
    b.type("La ");
    EXPECT_EQ(b.value, "La Venezia");
    b.key(ui::Key::End);
    b.key(ui::Key::Left);
    b.key(ui::Key::Backspace);
    EXPECT_EQ(b.value, "La Veneza") << "Backspace before the caret, in the middle";
    b.key(ui::Key::Delete);
    EXPECT_EQ(b.value, "La Venez") << "Delete after the caret";
    b.key(ui::Key::Home);
    b.key(ui::Key::Right);
    b.key(ui::Key::Right);
    b.key(ui::Key::Right);
    b.type("città ");
    EXPECT_EQ(b.value, "La città Venez") << "Unicode in the middle";
    b.key(ui::Key::Left);  // before the space, after the à
    b.key(ui::Key::Backspace);
    EXPECT_EQ(b.value, "La citt Venez") << "a whole character (à, two bytes) removed";
}

TEST(TextField214, SelectionCopyCutPasteAndSelectAll) {
    Bench214 b;
    b.value = "Regno di Napoli";
    b.focus();
    b.key(ui::Key::Home);
    for (int i = 0; i < 5; ++i) b.key(ui::Key::Right, true);  // Shift+Right x5: "Regno"
    b.key(ui::Key::Copy);
    EXPECT_EQ(b.clipboard, "Regno");
    b.type("Ducato");  // typing replaces the selection
    EXPECT_EQ(b.value, "Ducato di Napoli");
    b.key(ui::Key::SelectAll);
    b.key(ui::Key::Cut);
    EXPECT_EQ(b.clipboard, "Ducato di Napoli");
    EXPECT_TRUE(b.value.empty());
    b.clipboard = "Linea uno\nlinea\tdue\x01 con troppe lettere per il campo";
    b.key(ui::Key::Paste);
    EXPECT_EQ(b.value, "Linea uno linea due ") << "line breaks become spaces, control characters go, 20 characters at most";
    b.key(ui::Key::SelectAll);
    b.key(ui::Key::Delete);
    EXPECT_TRUE(b.value.empty());
}

TEST(TextField214, EditingChordsAreTheFieldsOnlyWithTheFocus) {
    Bench214 b;
    b.frame();
    ui::Event copy{ui::Event::Type::KeyDown};
    copy.key = ui::Key::Copy;
    EXPECT_FALSE(b.ctx->handle(copy)) << "without a field with the focus, Ctrl+C is the game's";
    b.focus();
    EXPECT_TRUE(b.ctx->handle(copy));
    ui::Event left{ui::Event::Type::KeyDown};
    left.key = ui::Key::Left;
    EXPECT_TRUE(b.ctx->handle(left)) << "the arrows move the caret, not the map";
}

TEST(Animation214, ModalsAndPagesAppearAndReducedMotionIsImmediate) {
    Bench214 b;
    std::vector<std::string> cues;
    b.ctx->on_cue = [&](std::string_view c) { cues.emplace_back(c); };
    const auto modal = [](ui::Context& c) {
        c.begin_modal("m", ui::Rect{400, 200, 300, 200}, "");
        c.end_modal();
    };
    b.frame(modal);
    ASSERT_EQ(cues.size(), 1u);
    EXPECT_EQ(cues[0], "ui.open") << "a window that opens has its sound";
    std::size_t first = b.canvas.commands.size();
    b.t += 0.5;
    b.frame(modal);
    EXPECT_LT(b.canvas.commands.size(), first) << "after ~180 ms the fading cover is gone";
    EXPECT_EQ(cues.size(), 1u) << "no sound while it stays open";
    // Reduced motion: no cover from the first frame.
    Bench214 r;
    r.ctx->set_reduced_motion(true);
    r.frame(modal);
    const std::size_t reduced = r.canvas.commands.size();
    r.t += 0.5;
    r.frame(modal);
    EXPECT_EQ(r.canvas.commands.size(), reduced);
    EXPECT_FLOAT_EQ(r.ctx->ease(0.01f, 0.18f), 1.0f);
    EXPECT_LT(b.ctx->ease(0.01f, 0.18f), 1.0f);
    EXPECT_FLOAT_EQ(b.ctx->ease(0.2f, 0.18f), 1.0f);
}

TEST(Animation214, ButtonHoverFadesInAboutATenthOfASecondAndPressesHaveTheirSound) {
    Bench214 b;
    std::vector<std::string> cues;
    b.ctx->on_cue = [&](std::string_view c) { cues.emplace_back(c); };
    const auto button = [](ui::Context& c) { (void)ui::button(c, "btn", "Prova", ui::Rect{100, 300, 120, 38}); };
    b.frame(button);
    (void)b.ctx->handle(ui::Event{ui::Event::Type::MouseMove, 150, 319});
    b.frame(button);
    b.frame(button);
    const float partial = b.ctx->state("btn").hover;
    EXPECT_GT(partial, 0.0f);
    EXPECT_LT(partial, 1.0f) << "two frames: not yet the full hover colour";
    for (int i = 0; i < 8; ++i) b.frame(button);
    EXPECT_FLOAT_EQ(b.ctx->state("btn").hover, 1.0f) << "about 100 ms later";
    (void)b.ctx->handle(ui::Event{ui::Event::Type::MouseDown, 150, 319});
    (void)b.ctx->handle(ui::Event{ui::Event::Type::MouseUp, 150, 319});
    b.frame(button);
    ASSERT_FALSE(cues.empty());
    EXPECT_EQ(cues.back(), "ui.press");
}

// A question opened over a page that is itself a window (two windows of the same depth, one begun after the other): Tab
// stays in the question, the one on top (phase 2.14).
TEST(Accessibility214, TabStaysInTheWindowOnTopOfAnother) {
    Bench214 b;
    const auto draw = [](ui::Context& c) {
        c.begin_modal("page", ui::Rect{100, 100, 600, 400}, "");
        (void)ui::button(c, "row.0", "Riga", ui::Rect{120, 150, 200, 38});
        (void)ui::button(c, "row.1", "Riga", ui::Rect{120, 200, 200, 38});
        c.end_modal();
        (void)ui::confirm(c, "ask", "Caricare?", "La partita in corso viene sostituita.", "Carica", "Annulla");
    };
    b.frame(draw);
    b.frame(draw);
    EXPECT_EQ(b.ctx->focus().focused(), "ask.cancel") << "the safe answer first";
    for (int i = 0; i < 5; ++i) {
        ui::Event tab{ui::Event::Type::KeyDown};
        tab.key = ui::Key::Tab;
        (void)b.ctx->handle(tab);
        b.frame(draw);
        EXPECT_TRUE(b.ctx->focus().focused().starts_with("ask.")) << b.ctx->focus().focused();
    }
}

TEST(Accessibility214, TabStaysInTheQuestionOverThePauseAndAPageWithAList) {
    Bench214 b;
    const auto draw = [](ui::Context& c) {
        c.begin_modal("pause", ui::Rect{10, 10, 200, 600}, "pause.resume");
        (void)ui::button(c, "pause.resume", "Riprendi", ui::Rect{20, 100, 180, 38});
        c.end_modal();
        c.begin_modal("page.carica", ui::Rect{250, 50, 800, 600}, "");
        (void)ui::button(c, "page.back", "Indietro", ui::Rect{260, 600, 120, 38});
        ui::list(c, "page.load.list", ui::Rect{260, 100, 700, 400}, 6, 60.0f, [&](int i, const ui::Rect& row) {
            (void)c.interact("load.save." + std::to_string(i), row);
        });
        c.end_modal();
        (void)ui::confirm(c, "load.confirm", "Caricare?", "La partita in corso viene sostituita.", "Carica", "Annulla");
    };
    b.frame(draw);
    b.frame(draw);
    for (int i = 0; i < 4; ++i) {
        ui::Event tab{ui::Event::Type::KeyDown};
        tab.key = ui::Key::Tab;
        (void)b.ctx->handle(tab);
        b.frame(draw);
        EXPECT_TRUE(b.ctx->focus().focused().starts_with("load.confirm.")) << b.ctx->focus().focused();
    }
}

// The Enter that opens a question (from a row with the keyboard focus) does not also answer it (phase 2.14).
TEST(Accessibility214, TheKeyThatOpensAQuestionDoesNotAnswerIt) {
    Bench214 b;
    bool asking = false;
    ui::ConfirmResult answer = ui::ConfirmResult::None;
    const auto draw = [&](ui::Context& c) {
        if (ui::button(c, "row", "Carica", ui::Rect{100, 300, 200, 38})) asking = true;
        if (asking) {
            answer = ui::confirm(c, "ask", "Caricare?", "La partita in corso viene sostituita.", "Carica", "Annulla");
            if (answer != ui::ConfirmResult::None) asking = false;
        }
    };
    b.frame(draw);
    ui::Event tab{ui::Event::Type::KeyDown};
    tab.key = ui::Key::Tab;
    b.ctx->focus().set("row", true);  // the row reached with the keyboard (the bench has a text field before it)
    b.frame(draw);
    ASSERT_EQ(b.ctx->focus().focused(), "row");
    ui::Event enter{ui::Event::Type::KeyDown};
    enter.key = ui::Key::Enter;
    (void)b.ctx->handle(enter);
    b.frame(draw);
    EXPECT_TRUE(asking) << "the question stays open";
    EXPECT_EQ(answer, ui::ConfirmResult::None);
    b.frame(draw);
    EXPECT_EQ(b.ctx->focus().focused(), "ask.cancel");
    (void)b.ctx->handle(tab);
    b.frame(draw);
    (void)b.ctx->handle(enter);
    b.frame(draw);
    EXPECT_EQ(answer, ui::ConfirmResult::Confirm) << "Tab to «Carica», then Enter";
}
