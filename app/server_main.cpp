#include <iostream>
#include "me/server.hpp"

int main(){
    std::cout << "listening on 127.0.0.1:9000" << std::endl;
    me::runServer(9000);
    std::cout << "server stopped" << std::endl;
}