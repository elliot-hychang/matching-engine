#include <iostream>
#include "me/order_book.hpp"
#include <vector>
#include <random>
#include <chrono>
#include <algorithm>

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

double runMixed(const std::vector<Request>& requests){
    
    // 建立 OrderBook
    me::OrderBook book;
    // 按開始
    auto start=std:: chrono::steady_clock::now();
    // 迴圈：每張單送進 addOrder，累加成交筆數
    std::size_t tradeCount =0;
    for(const Request& r:requests){
        auto result =book.addOrder(r.orderId,r.side,r.price,r.qty);
        tradeCount+=result->size();
    }
    // 按停止
    auto end= std::chrono::steady_clock::now();
    // 印出成交筆數、每秒幾張
    std::chrono::duration<double> elapsed = end-start;
    std::cout <<  "trades:  " <<  tradeCount << "\n";

    return static_cast<double>(requests.size())/elapsed.count();
}

double runCancel(const std::vector<Request>& requests){
    me::OrderBook book;
    for(const Request& r:requests){
        book.addOrder(r.orderId,r.side,r.price,r.qty);
    }

    std::size_t cancelCount =0;
    
    auto shuffled = requests;                                
    std::mt19937_64 rng(7);                               
    std::shuffle(shuffled.begin(), shuffled.end(), rng);    
    auto start=std::chrono::steady_clock::now();
    for(const Request& r:shuffled){
        if(book.cancelOrder(r.orderId)){
            cancelCount++;
        }
    }
    auto end= std::chrono::steady_clock::now();
    std::chrono::duration<double> elapsed = end-start;
    std::cout << "cancelled: " << cancelCount << "\n";

    return static_cast<double>(requests.size())/elapsed.count();
}

void runLatency(const std::vector<Request>& requests){
    me::OrderBook book;
    std::vector<std::int64_t> latencies;
    latencies.reserve(requests.size());     

    for(const Request& r:requests){
        auto start = std::chrono::steady_clock::now();
        book.addOrder(r.orderId,r.side,r.price,r.qty);                       
        auto end = std::chrono::steady_clock::now();
        latencies.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(end-start).count());
    }

    std::sort(latencies.begin(), latencies.end());
    std::cout << "p50: " << latencies[latencies.size()/2] << " ns\n";
    std::cout << "p99: " << latencies[(latencies.size()*99)/100] << " ns\n";
}

int main(){
    auto requests= makeRequests(1000000);

    auto buys=requests;
    for(Request& r:buys){
        r.side=me::Side::Buy;
    }

    std::vector<double> results;
    for(int i=0;i<11;i++){
        results.push_back(runMixed(requests));
    }


    std::sort(results.begin(), results.end());   // 從小排到大
    std::cout << "median orders/sec: " << results[results.size()/2] << "\n";
    std::cout << "min: " << results.front() << "  max: " << results.back() << "\n";

    std::vector<double> addResults;
    for(int i=0;i<11;i++){
        addResults.push_back(runMixed(buys));
    }


    std::sort(addResults.begin(), addResults.end());   // 從小排到大
    std::cout << "add-only median orders/sec: " << addResults[addResults.size()/2] << "\n";
    std::cout << "min: " << addResults.front() << "  max: " << addResults.back() << "\n";

    std::vector<double> cancelResults;
    for(int i=0;i<11;i++){
        cancelResults.push_back(runCancel(buys));
    }

    std::sort(cancelResults.begin(), cancelResults.end());
    std::cout << "cancel median orders/sec: " << cancelResults[cancelResults.size()/2] << "\n";
    std::cout << "min: " << cancelResults.front() << "  max: " << cancelResults.back() << "\n";
    runLatency(requests);
}