#pragma once
// D44: presentation-only events (menu buttons, the x1 / x2 toggle). They never reach the rules:
// the game's own events come from the core EventBus; these come from the view's buttons. The
// audio view subscribes to both, so neither the rules nor the buttons know that sound exists.
#include <functional>
#include <utility>
#include <vector>

namespace farm::view {

enum class UiEvent : unsigned char { Button, SpeedX1, SpeedX2 };

class UiBus {
public:
    using Handler = std::function<void(UiEvent)>;
    void subscribe(Handler h) { handlers_.push_back(std::move(h)); }
    void publish(UiEvent e) const {
        for (const auto& h : handlers_) h(e);
    }

private:
    std::vector<Handler> handlers_;
};

} // namespace farm::view
