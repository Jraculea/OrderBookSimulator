#include "Headers/EventManager.hpp"

EventManager& EventManager::getInstance() {
    static EventManager instance;

    return instance;
}

void EventManager::pushEvent(std::string event) {
    std::scoped_lock lock(eventsMutex_);
    
    recentEvents_.push_front(std::move(event));
    
    if (recentEvents_.size() > kMaxEvents) {
        recentEvents_.pop_back();
    }
}

std::deque<std::string> EventManager::getRecentEvents() const {
    std::scoped_lock lock(eventsMutex_);
    
    return recentEvents_;
}
