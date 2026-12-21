#pragma once
#include "me/types.hpp"
namespace me{
    struct Trade{
        Price price;
        Quantity quantity;
        OrderId orderIdBuy;
        OrderId orderIdSell;
    };
}
