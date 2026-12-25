#include <iostream>
#include "me/order_book.hpp"
#include <vector>
#include <random>

struct Request{
    me::Price price;
    me::Quantity qty;
    me::OrderId orderId;
    me::Side side;
};

std::vector<Request> makeRequests(int ordernum){
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<me::Price> priceDist(9900,10100);
    std::uniform_int_distribution<me::Quantity> qtyDist(1,100);
    std::uniform_int_distribution<int> sideDist(0, 1);

    std::vector<Request> requests;
    for(int i=0;i<ordernum;i++){
        Request r{};
        r.orderId=i+1;
        r.price=priceDist(rng);
        r.qty = qtyDist(rng);
        r.side = (sideDist(rng) == 0) ? me::Side::Buy : me::Side::Sell;
        requests.push_back(r);
    }

    return requests;
}

int main(){
    for (const Request& r : makeRequests(10)) {
    std::cout << r.orderId << ' ' << r.price << ' ' << r.qty << '\n';
    }
}