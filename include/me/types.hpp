#pragma once
#include <cstdint>
namespace me{
    using Price = std::int64_t;
    using Quantity = std::int64_t;
    using OrderId = std::int64_t;
    using SeqNum = std::int64_t;
    
    enum class Side {Buy,Sell};
}//namespace me
