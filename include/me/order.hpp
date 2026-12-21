#pragma once
#include "me/types.hpp"
namespace me{
    struct Order{
        Price price;
        mutable Quantity quantity;
        OrderId orderId;
        SeqNum seqNum;
        Side side;
    };
} 
