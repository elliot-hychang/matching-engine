#include <chrono>
#include <cstdio>
#include <iostream>
#include <vector>
#include "me/trade_store.hpp"

double runEach(const std::vector<me::Trade>& trades){
    std::remove("bench.db");               
    me::TradeStore store("bench.db");      

    auto start = std::chrono::steady_clock::now();
    for(const me::Trade& t : trades){
        store.save(t);                          
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end-start;
    return static_cast<double>(trades.size())/elapsed.count();                            
}

double runBatch(const std::vector<me::Trade>& trades){
    std::remove("bench.db");               
    me::TradeStore store("bench.db");      

    auto start = std::chrono::steady_clock::now();
    
    store.saveAll(trades);                          
    
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end-start;
    return static_cast<double>(trades.size())/elapsed.count();                            
}

int main(){
    std::vector<me::Trade> trades(1000, me::Trade{.price = 100, .quantity = 1, .orderIdBuy = 2, .orderIdSell = 1});
    std::cout << "each commit: " << runEach(trades) << " trades/sec\n";
    std::cout << "one transaction: " << runBatch(trades) << " trades/sec\n";
    std::vector<me::Trade> many(100000, trades[0]);
    std::cout << "one transaction, 100k: " << runBatch(many) << " trades/sec\n";
}