#include <iostream>
#include "me/order_book.hpp"
#include <vector>
#include <random>
#include <chrono>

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
    // 1. 產生 100 萬張單，存進變數 requests
    auto requests= makeRequests(1000000);
    // 2. 建立 OrderBook
    me::OrderBook book;
    // 3. 按開始
    auto start=std:: chrono::steady_clock::now();
    // 4. 迴圈：每張單送進 addOrder，累加成交筆數
    std::size_t tradeCount =0;
    for(const Request& r:requests){
        auto result =book.addOrder(r.orderId,r.side,r.price,r.qty);
        tradeCount+=result->size();
    }
    // 5. 按停止
    auto end= std::chrono::steady_clock::now();
    // 6. 印出成交筆數、每秒幾張
    std::chrono::duration<double> elapsed = end-start;
    std::cout <<  "trades:  " <<  tradeCount << "\n";
    std::cout << "orders/sec: " << static_cast<double>(requests.size())/elapsed.count() << "\n";
}