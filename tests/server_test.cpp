#include <gtest/gtest.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "me/server.hpp"
#include "me/trade_store.hpp"

using namespace me;

namespace {

// Outside the default ephemeral range, and different for tests running in parallel.
std::uint16_t findFreePort() {
    const int start = ::getpid() % 10000;
    for (int i = 0; i < 100; ++i) {
        const auto port = static_cast<std::uint16_t>(20000 + (start + i) % 10000);
        try {
            listenOn(port);
            return port;
        } catch (const std::system_error&) {
            // in use, try the next one
        }
    }
    throw std::runtime_error("no free port");
}

// A blocking client with a receive timeout, so a missing reply fails instead of hanging.
class TestClient {
public:
    explicit TestClient(std::uint16_t port, int receiveBuffer = 0)
        : socket_(::socket(AF_INET, SOCK_STREAM, 0)) {
        if (receiveBuffer > 0) {
            ::setsockopt(fd(), SOL_SOCKET, SO_RCVBUF, &receiveBuffer, sizeof(receiveBuffer));
        }
        const timeval timeout{.tv_sec = 5, .tv_usec = 0};
        ::setsockopt(fd(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        ::setsockopt(fd(), SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
            throw std::system_error(errno, std::generic_category(), "connect");
        }
    }

    // Returns false if the connection broke before everything was sent.
    bool send(std::string_view data) {
        while (!data.empty()) {
            const ssize_t n = ::send(fd(), data.data(), data.size(), MSG_NOSIGNAL);
            if (n <= 0) {
                return false;
            }
            data.remove_prefix(static_cast<std::size_t>(n));
        }
        return true;
    }

    // Reads exactly `size` bytes; shorter if the server closes or stays silent.
    std::string read(std::size_t size) {
        std::string data(size, '\0');
        std::size_t received = 0;
        while (received < size) {
            const ssize_t n = ::recv(fd(), data.data() + received, size - received, 0);
            if (n <= 0) {
                break;
            }
            received += static_cast<std::size_t>(n);
        }
        data.resize(received);
        return data;
    }

    void expectReply(const std::string& expected) { EXPECT_EQ(read(expected.size()), expected); }

    bool closedByServer() {
        char byte = 0;
        const ssize_t n = ::recv(fd(), &byte, 1, 0);
        return n == 0 || (n == -1 && errno == ECONNRESET);
    }

    // Closes with RST instead of the normal FIN.
    void reset() {
        const linger option{.l_onoff = 1, .l_linger = 0};
        ::setsockopt(fd(), SOL_SOCKET, SO_LINGER, &option, sizeof(option));
        close();
    }

    void close() { socket_ = Socket(-1); }

private:
    int fd() const { return socket_.get(); }
    Socket socket_;
};

// Runs the real server in a child process, with its trades in a temporary file.
class Server : public ::testing::Test {
protected:
    void SetUp() override {
        port_ = findFreePort();
        dbPath_ = std::filesystem::temp_directory_path() /
                  ("me_server_" + std::to_string(::getpid()) + ".db");
        std::filesystem::remove(dbPath_);

        child_ = ::fork();
        ASSERT_NE(child_, -1);
        if (child_ == 0) {
            ::prctl(PR_SET_PDEATHSIG, SIGKILL);  // do not outlive a crashed test
            try {
                TradeStore store(dbPath_.string());
                runServer(port_, store);
                ::_exit(0);
            } catch (const std::exception& e) {
                std::cerr << "server: " << e.what() << std::endl;
                ::_exit(1);
            }
        }
        waitUntilListening();
    }

    void TearDown() override {
        if (child_ > 0) {
            EXPECT_EQ(stop(SIGTERM), 0) << "server did not exit cleanly";
        }
        std::filesystem::remove(dbPath_);
    }

    TestClient connect(int receiveBuffer = 0) { return TestClient(port_, receiveBuffer); }

    // Returns the exit code, or -1 if the server was killed by a signal or did not stop.
    int stop(int signal) {
        ::kill(child_, signal);
        const pid_t pid = child_;
        child_ = -1;
        int status = 0;
        for (int i = 0; i < 500; ++i) {
            if (::waitpid(pid, &status, WNOHANG) == pid) {
                return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        ::kill(pid, SIGKILL);
        ::waitpid(pid, &status, 0);
        return -1;
    }

    std::vector<Trade> savedTrades() { return TradeStore(dbPath_.string()).recentTrades(100); }

private:
    void waitUntilListening() {
        for (int i = 0; i < 500; ++i) {
            try {
                connect();
                return;
            } catch (const std::system_error&) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        FAIL() << "server did not start";
    }

    std::uint16_t port_ = 0;
    std::filesystem::path dbPath_;
    pid_t child_ = -1;
};

const std::string kUnknownOrder = "REJECT unknown order id\n";

}  // namespace

// ---- Message framing --------------------------------------------------------

TEST_F(Server, HandlesHalfLines) {
    auto client = connect();
    client.send("BUY 1 1");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));  // make it arrive separately
    client.send("00 5\n");
    client.expectReply("OK\n");
}

TEST_F(Server, HandlesSeveralLinesAtOnce) {
    auto client = connect();
    client.send("BUY 1 100 5\nHELLO\nCANCEL 1\n");
    client.expectReply("OK\nREJECT unknown command\nOK\n");
}

TEST_F(Server, ClosesClientThatSendsTooLongLine) {
    auto client = connect();
    client.send(std::string(300, 'A'));
    client.expectReply("REJECT line too long\n");
    EXPECT_TRUE(client.closedByServer());

    auto other = connect();
    other.send("CANCEL 1\n");
    other.expectReply(kUnknownOrder);
}

// ---- Several clients --------------------------------------------------------

TEST_F(Server, IdleClientDoesNotBlockOthers) {
    auto idle = connect();
    auto half = connect();
    half.send("BUY 1 1");

    auto active = connect();
    active.send("BUY 2 100 5\n");
    active.expectReply("OK\n");

    half.send("00 5\n");
    half.expectReply("OK\n");
}

TEST_F(Server, MatchesOrdersFromTwoClientsAndSavesTheTrade) {
    auto seller = connect();
    seller.send("SELL 1 100 5\n");
    seller.expectReply("OK\n");

    auto buyer = connect();
    buyer.send("BUY 2 101 3\n");
    buyer.expectReply("TRADE 100 3 2 1\nOK\n");

    const auto trades = savedTrades();  // already saved when the reply arrives
    ASSERT_EQ(trades.size(), 1U);
    EXPECT_EQ(trades[0].price, 100);
    EXPECT_EQ(trades[0].quantity, 3);
    EXPECT_EQ(trades[0].orderIdBuy, 2);
    EXPECT_EQ(trades[0].orderIdSell, 1);
}

TEST_F(Server, ServesManyClients) {
    std::vector<TestClient> clients;
    for (int i = 0; i < 100; ++i) {
        clients.push_back(connect());
    }
    for (auto& client : clients) {
        client.send("CANCEL 1\n");
    }
    for (auto& client : clients) {
        client.expectReply(kUnknownOrder);
    }
}

// ---- Clients that misbehave -------------------------------------------------

TEST_F(Server, SurvivesNormalDisconnect) {
    auto other = connect();
    {
        auto leaving = connect();
        leaving.send("BUY 1 1");
    }
    other.send("CANCEL 1\n");
    other.expectReply(kUnknownOrder);
}

TEST_F(Server, SurvivesConnectionReset) {
    auto other = connect();
    auto broken = connect();
    broken.send("CANCEL 1\n");
    broken.expectReply(kUnknownOrder);
    broken.reset();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    other.send("CANCEL 1\n");
    other.expectReply(kUnknownOrder);
}

TEST_F(Server, SurvivesClientThatLeavesWithoutReadingReplies) {
    auto other = connect();
    auto rude = connect();
    for (int i = 0; i < 20; ++i) {
        if (!rude.send(std::string(1000, '\n'))) {
            break;
        }
    }
    rude.close();
    other.send("CANCEL 1\n");
    other.expectReply(kUnknownOrder);
}

TEST_F(Server, SlowReaderGetsEveryReplyAndDoesNotBlockOthers) {
    // Each one-byte line gets a 21-byte reply: 2.5 MB, more than the socket buffers hold here.
    // The pause lets the server read all the input first, so the replies that did not fit can
    // only be sent after waiting for EPOLLOUT.
    const std::string reply = "REJECT empty command\n";
    constexpr std::size_t kLines = 120000;

    auto slow = connect(4096);
    std::thread sender([&slow] { slow.send(std::string(kLines, '\n')); });
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));

    auto other = connect();
    other.send("CANCEL 1\n");
    other.expectReply(kUnknownOrder);

    std::size_t correct = 0;
    while (correct < kLines && slow.read(reply.size()) == reply) {
        ++correct;
    }
    sender.join();
    EXPECT_EQ(correct, kLines);
}

// ---- Shutdown ---------------------------------------------------------------

TEST_F(Server, StopsCleanlyOnCtrlC) {
    auto client = connect();
    client.send("CANCEL 1\n");
    client.expectReply(kUnknownOrder);
    EXPECT_EQ(stop(SIGINT), 0);
    EXPECT_TRUE(client.closedByServer());
}
