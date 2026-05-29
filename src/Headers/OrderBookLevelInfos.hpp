#pragma once

#include "Structs/LevelInfo.hpp"

class OrderBookLevelInfos {
    public:
        OrderBookLevelInfos(const LevelInfos& bids, const LevelInfos& asks)
            : bids_{ bids }
            , asks_{ asks }
        { }

        const LevelInfos& GetBids() const { return bids_; }
        const LevelInfos& GetAsks() const { return asks_; }
    
    private:
        LevelInfos bids_;
        LevelInfos asks_;
};
