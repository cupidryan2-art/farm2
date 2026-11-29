#pragma once
// Publish / subscribe for game events. It only NOTIFIES (view animations, sounds, analytics):
// the rules have already advanced when an event is published and never wait for a handler.
#include <functional>
#include <utility>
#include <vector>

#include "core/game/GameTypes.h"

namespace farm {

class EventBus {
public:
    using Handler = std::function<void(const GameEvent&)>;
    int subscribe(Handler h) {
        handlers_.emplace_back(++nextId_, std::move(h));
        return nextId_;
    }
    void unsubscribe(int id) {
        for (auto it = handlers_.begin(); it != handlers_.end(); ++it)
            if (it->first == id) { handlers_.erase(it); return; }
    }
    void publish(const GameEvent& e) const {
        for (const auto& [id, h] : handlers_) h(e);
    }

private:
    std::vector<std::pair<int, Handler>> handlers_;
    int nextId_ = 0;
};

} // namespace farm
