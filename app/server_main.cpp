#include <iostream>
#include "me/server.hpp"

int main(){
    me::Socket listener = me::listenOn(9000);
    std::cout << "listening, fd " << listener.get() << std::endl;

    while(true){
        me::Socket client = me::acceptClient(listener);
        std::cout << "client connected, fd " << client.get() << std::endl;
        me::handleClient(client);                                   
        std::cout << "client disconnected" << std::endl;            
    }
}