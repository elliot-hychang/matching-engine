#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "me/line_buffer.hpp"
#include "me/server.hpp"
#include "me/trade_store.hpp"

constexpr std::uint16_t kPort = 9100;

class BenchServer{
public:
    explicit BenchServer(const std::string& dbPath) : child(fork()){
        if(child == -1){ throw std::system_error(errno, std::generic_category(), "fork"); }
        if(child == 0){
            try{
                me::TradeStore store(dbPath);
                me::runServer(kPort, store);
                _exit(0);
            }catch(const std::exception& e){
                std::cerr << "server: " << e.what() << std::endl;
                _exit(1);
            }
        }
    }
    ~BenchServer(){
        kill(child, SIGTERM);
        waitpid(child, nullptr, 0);
    }
    BenchServer(const BenchServer&) = delete;
    BenchServer& operator=(const BenchServer&) = delete;

private:
    pid_t child;
};

class Connection{
public:
    Connection() : socket(-1){
        for(int i = 0; i < 200; ++i){
            socket = me::Socket(::socket(AF_INET, SOCK_STREAM, 0));
            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            addr.sin_port = htons(kPort);
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if(connect(socket.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0){
                const int on = 1;
                setsockopt(socket.get(), IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        throw std::runtime_error("cannot connect");
    }

    void sendAll(const std::string& data){
        std::size_t sent = 0;
        while(sent < data.size()){
            const ssize_t n = send(socket.get(), data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
            if(n <= 0){ throw std::runtime_error("send failed"); }
            sent += static_cast<std::size_t>(n);
        }
    }

    void waitReply(){
        while(true){
            while(const auto line = lines.nextLine()){
                if(line->starts_with("TRADE")){ ++trades; continue; }
                if(*line != "OK"){ throw std::runtime_error("unexpected reply: " + *line); }
                return;
            }
            char buf[65536];
            const ssize_t n = recv(socket.get(), buf, sizeof(buf), 0);
            if(n <= 0){ throw std::runtime_error("connection closed"); }
            lines.append(std::string_view(buf, static_cast<std::size_t>(n)));
        }
    }

    std::size_t tradeCount() const { return trades; }

private:
    me::Socket socket;
    me::LineBuffer lines;
    std::size_t trades = 0;
};

std::vector<std::string> makeOrders(int count){
    std::mt19937_64 rng(42);
    std::uniform_int_distribution<me::Price> priceDist(9900, 10100);
    std::uniform_int_distribution<me::Quantity> qtyDist(1, 100);
    std::uniform_int_distribution<int> sideDist(0, 1);

    std::vector<std::string> orders;
    for(int i = 0; i < count; ++i){
        const auto price = priceDist(rng);
        const auto qty = qtyDist(rng);
        const std::string side = sideDist(rng) == 0 ? "BUY " : "SELL ";
        orders.push_back(side + std::to_string(i + 1) + " " + std::to_string(price) + " " + std::to_string(qty) + "\n");
    }
    return orders;
}

struct Percentiles{
    double p50;
    double p99;
};

Percentiles measureRoundTrips(Connection& client, const std::vector<std::string>& orders){
    std::vector<double> latencies;
    latencies.reserve(orders.size());
    for(const std::string& order : orders){
        const auto start = std::chrono::steady_clock::now();
        client.sendAll(order);
        client.waitReply();
        const auto end = std::chrono::steady_clock::now();
        latencies.push_back(std::chrono::duration<double, std::micro>(end - start).count());
    }
    std::sort(latencies.begin(), latencies.end());
    return {latencies[latencies.size() / 2], latencies[latencies.size() * 99 / 100]};
}

struct LatencyResult{
    Percentiles resting;
    Percentiles trading;
};

LatencyResult runLatency(const std::string& dbPath, int count){
    std::vector<std::string> sells;
    std::vector<std::string> buys;
    for(int i = 1; i <= count; ++i){
        sells.push_back("SELL " + std::to_string(i) + " 10000 1\n");
        buys.push_back("BUY " + std::to_string(count + i) + " 10000 1\n");
    }

    const BenchServer server(dbPath);
    Connection client;
    const Percentiles resting = measureRoundTrips(client, sells);
    const Percentiles trading = measureRoundTrips(client, buys);
    if(client.tradeCount() != buys.size()){ throw std::runtime_error("every buy must trade once"); }
    return {resting, trading};
}

double runThroughput(const std::string& dbPath, const std::vector<std::string>& orders){
    constexpr std::size_t batch = 100;
    const BenchServer server(dbPath);
    Connection client;

    const auto start = std::chrono::steady_clock::now();
    for(std::size_t i = 0; i < orders.size(); i += batch){
        const std::size_t last = std::min(i + batch, orders.size());
        std::string data;
        for(std::size_t j = i; j < last; ++j){ data += orders[j]; }
        client.sendAll(data);
        for(std::size_t j = i; j < last; ++j){ client.waitReply(); }
    }
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    return static_cast<double>(orders.size()) / elapsed.count();
}

void print(const std::string& name, std::vector<double> values, const std::string& unit){
    std::sort(values.begin(), values.end());
    std::cout << name << values[values.size() / 2] << unit
              << "  (min " << values.front() << ", max " << values.back() << ")" << std::endl;
}

void runAll(const std::string& title, const std::string& dbPath, int rounds, int latencyOrders, int throughputOrders){
    std::vector<double> restingP50, restingP99, tradingP50, tradingP99, throughput;
    const auto orders = makeOrders(throughputOrders);
    for(int i = 0; i < rounds; ++i){
        std::filesystem::remove(dbPath);
        const LatencyResult latency = runLatency(dbPath, latencyOrders);
        restingP50.push_back(latency.resting.p50);
        restingP99.push_back(latency.resting.p99);
        tradingP50.push_back(latency.trading.p50);
        tradingP99.push_back(latency.trading.p99);
        std::filesystem::remove(dbPath);
        throughput.push_back(runThroughput(dbPath, orders));
    }
    std::filesystem::remove(dbPath);

    std::cout << "== " << title << std::endl;
    print("resting order p50: ", restingP50, " us");
    print("resting order p99: ", restingP99, " us");
    print("trading order p50: ", tradingP50, " us");
    print("trading order p99: ", tradingP99, " us");
    print("orders/sec:        ", throughput, "");
}

int main(){
    runAll("database in memory", ":memory:", 11, 20000, 100000);
    runAll("database on disk", "net_bench.db", 3, 100, 300);
}
