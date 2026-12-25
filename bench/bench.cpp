#include <iostream>
#include "me/order_book.hpp"

int main(){
    me::OrderBook book;
    book.addOrder(1,me::Side::Buy,1,1);

    std::cout << *book.bestBid() << '\n';
}