#pragma once

#include <deque>
#include <mutex>
#include <string>

class EventManager {
    public:
        static EventManager& getInstance();
        
        void pushEvent(std::string event);
        std::deque<std::string> getRecentEvents() const;
        
    private:
        EventManager() = default;
        ~EventManager() = default;
        EventManager(const EventManager&) = delete;
        EventManager& operator=(const EventManager&) = delete;
        
        mutable std::mutex eventsMutex_;
        std::deque<std::string> recentEvents_;
        static constexpr std::size_t kMaxEvents = 15;
};

inline void PushEvent(std::string event) {
    EventManager::getInstance().pushEvent(std::move(event));
}
