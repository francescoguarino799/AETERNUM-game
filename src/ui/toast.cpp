#include "ui/toast.hpp"

#include <algorithm>

#include "ui/components.hpp"

namespace aeternum::ui {

double ToastQueue::duration_of(ToastSeverity s) {
    switch (s) {
        case ToastSeverity::Info:
        case ToastSeverity::Success: return 4.0;
        case ToastSeverity::Warning: return 7.0;
        case ToastSeverity::Error: return 9.0;
    }
    return 4.0;
}

int ToastQueue::priority(ToastSeverity s) { return static_cast<int>(s); }

const char* ToastQueue::word(ToastSeverity s) {
    switch (s) {
        case ToastSeverity::Info: return "Notizia";
        case ToastSeverity::Success: return "Fatto";
        case ToastSeverity::Warning: return "Avviso";
        case ToastSeverity::Error: return "Errore";
    }
    return "";
}

const char* ToastQueue::icon(ToastSeverity s) {
    switch (s) {
        case ToastSeverity::Info: return "info";
        case ToastSeverity::Success: return "circle-check";
        case ToastSeverity::Warning: return "triangle-alert";
        case ToastSeverity::Error: return "octagon-alert";
    }
    return "info";
}

namespace {

double duration(const ToastSpec& s) { return s.duration > 0 ? s.duration : ToastQueue::duration_of(s.severity); }

// The more severe first, then the older.
bool before(const Toast& a, const Toast& b) {
    const int pa = ToastQueue::priority(a.spec.severity), pb = ToastQueue::priority(b.spec.severity);
    return pa != pb ? pa > pb : a.since < b.since;
}

}  // namespace

std::uint64_t ToastQueue::push(ToastSpec spec, double now) {
    // The same message again: counted, and its time starts over.
    for (std::vector<Toast>* list : {&visible_, &waiting_}) {
        for (Toast& t : *list) {
            if (t.spec.text != spec.text || t.spec.severity != spec.severity) continue;
            ++t.count;
            t.since = now;
            if (list == &visible_) t.expires = now + duration(t.spec);
            return t.id;
        }
    }
    Toast t;
    t.id = next_++;
    t.spec = std::move(spec);
    t.since = now;
    const std::uint64_t id = t.id;
    if (visible_.size() < limit_) {
        show(std::move(t), now);
        return id;
    }
    // Full: a more severe one takes the place of the mildest shown, which waits again.
    auto mildest = std::min_element(visible_.begin(), visible_.end(), [](const Toast& a, const Toast& b) {
        const int pa = priority(a.spec.severity), pb = priority(b.spec.severity);
        return pa != pb ? pa < pb : a.since > b.since;
    });
    if (priority(t.spec.severity) > priority(mildest->spec.severity)) {
        Toast back = std::move(*mildest);
        visible_.erase(mildest);
        back.shown = 0;
        waiting_.push_back(std::move(back));
        show(std::move(t), now);
    } else {
        waiting_.push_back(std::move(t));
    }
    std::stable_sort(waiting_.begin(), waiting_.end(), before);
    if (waiting_.size() > kWaiting) waiting_.pop_back();  // the mildest and newest of those waiting
    return id;
}

void ToastQueue::show(Toast t, double now) {
    t.expires = now + duration(t.spec);
    visible_.push_back(std::move(t));
}

void ToastQueue::update(double now, bool animations) {
    const double dt = last_update_ > 0 ? std::clamp(now - last_update_, 0.0, 0.1) : 0.0;
    last_update_ = now;
    std::erase_if(visible_, [now](const Toast& t) { return now >= t.expires; });
    while (visible_.size() < limit_ && !waiting_.empty()) {
        Toast t = std::move(waiting_.front());
        waiting_.erase(waiting_.begin());
        show(std::move(t), now);
    }
    for (Toast& t : visible_) t.shown = animations ? std::min(1.0f, t.shown + static_cast<float>(dt / 0.18)) : 1.0f;
}

void ToastQueue::dismiss(std::uint64_t id) {
    std::erase_if(visible_, [id](const Toast& t) { return t.id == id; });
    std::erase_if(waiting_, [id](const Toast& t) { return t.id == id; });
}

void ToastQueue::hold(std::uint64_t id, double now, double seconds) {
    for (Toast& t : visible_)
        if (t.id == id) t.expires = std::max(t.expires, now + seconds);
}

void ToastQueue::set_limit(std::size_t n) {
    limit_ = std::clamp<std::size_t>(n, 1, kVisible);
    // The newest of the mildest go back to waiting.
    while (visible_.size() > limit_) {
        auto mildest = std::min_element(visible_.begin(), visible_.end(), [](const Toast& a, const Toast& b) {
            const int pa = priority(a.spec.severity), pb = priority(b.spec.severity);
            return pa != pb ? pa < pb : a.since > b.since;
        });
        Toast back = std::move(*mildest);
        visible_.erase(mildest);
        back.shown = 0;
        waiting_.insert(waiting_.begin(), std::move(back));
    }
    std::stable_sort(waiting_.begin(), waiting_.end(), before);
}

void ToastQueue::clear() {
    visible_.clear();
    waiting_.clear();
}

std::string draw_toasts(Context& ctx, ToastQueue& queue, float centre_x, float bottom, float width) {
    if (queue.visible().empty()) return {};
    const Theme& th = ctx.theme();
    const Layer was = ctx.layer();
    ctx.set_layer(Layer::Overlay);
    const float pad = th.size("space.3"), gap = th.size("space.2"), icon = th.size("icon.md"), close = th.size("control.compact");
    const float body = th.size("font.md"), small = th.size("font.xs");
    const float lh = ctx.line_height(Face::Ui, body), word_h = ctx.line_height(Face::UiBold, small);
    const float text_x = pad + icon + th.size("space.3");
    const float text_w = std::max(40.0f, width - text_x - close - pad);
    std::string action;
    std::uint64_t dismissed = 0;
    float y = bottom;
    // Newest at the bottom, nearest the eye's path from the map; the older ones climb.
    const std::vector<Toast> shown = queue.visible();
    for (auto it = shown.rbegin(); it != shown.rend(); ++it) {
        const Toast& t = *it;
        const std::vector<std::string> lines = ctx.wrap(Face::Ui, body, t.spec.text, text_w);
        const float h = pad * 2 + word_h + lh * static_cast<float>(std::max<std::size_t>(1, std::min<std::size_t>(lines.size(), 3)));
        const float slide = (1.0f - t.shown) * 16.0f;
        const Rect box{centre_x - width * 0.5f, y - h + slide, width, h};
        y -= h + gap;
        const std::string id = "toast." + std::to_string(t.id);
        const bool has_action = !t.spec.action.empty();
        const Interaction in = ctx.interact(id, box, true, has_action);
        if (in.hovered) queue.hold(t.id, ctx.now());
        const char* tone = t.spec.severity == ToastSeverity::Error     ? "status.danger"
                           : t.spec.severity == ToastSeverity::Warning ? "status.warning"
                           : t.spec.severity == ToastSeverity::Success ? "status.success"
                                                                       : "status.info";
        ctx.fill(box, th.color(in.hovered && has_action ? "surface.raised" : "surface.primary", 0.97f), th.size("radius.control"));
        ctx.frame(box, th.size("border.hairline"), th.color("accent.gold", 0.55f), th.size("radius.control"));
        ctx.fill(Rect{box.x, box.y, 3, box.h}, th.color(tone));  // the edge says the severity, the word and icon say it too
        ctx.icon(ToastQueue::icon(t.spec.severity), Rect{box.x + pad, box.y + pad, icon, icon}, th.color(tone));
        std::string head = ToastQueue::word(t.spec.severity);
        if (t.count > 1) head += "  ×" + std::to_string(t.count);
        ctx.text(Face::UiBold, small, head, box.x + text_x, ctx.centred_baseline(Face::UiBold, small, box.y + pad, word_h), th.color(tone));
        float ly = box.y + pad + word_h;
        for (std::size_t i = 0; i < lines.size() && i < 3; ++i) {
            const std::string line = i == 2 && lines.size() > 3 ? ctx.ellipsize(Face::Ui, body, lines[i] + " …", text_w) : lines[i];
            ctx.text(Face::Ui, body, line, box.x + text_x, ctx.centred_baseline(Face::Ui, body, ly, lh), th.color("text.primary"));
            ly += lh;
        }
        TooltipContent tip;
        if (lines.size() > 3) tip.text = t.spec.text;
        if (has_action) tip.consequence = t.spec.action_label.empty() ? std::string("Un clic apre i dettagli.") : "Un clic: " + t.spec.action_label + ".";
        if (!tip.empty()) ctx.tooltip(id, std::move(tip));
        focus_ring(ctx, id, box);
        ButtonOptions o = ButtonOptions::of(ButtonStyle::Quiet);
        o.description = "Chiude questa notizia.";
        if (icon_button(ctx, id + ".close", "action.close", Rect{box.x + box.w - close - 4, box.y + 4, close, close}, o)) dismissed = t.id;
        else if (in.triggered() && has_action) {
            action = t.spec.action;
            dismissed = t.id;  // done: it has been read
        }
    }
    if (dismissed != 0) queue.dismiss(dismissed);
    ctx.set_layer(was);
    return action;
}

}  // namespace aeternum::ui
