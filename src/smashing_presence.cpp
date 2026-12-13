// smashing_presence.cpp -- Discord Rich Presence for Smashing.
//
// Talks to the Discord desktop app over its local IPC pipe
// (\\.\pipe\discord-ipc-N on Windows, a Unix socket elsewhere). No Discord
// library and no network access: if Discord is not running nothing happens,
// and the exe keeps importing system DLLs only, which the release packager
// requires. (Discord's current recommendation is its Social SDK; this older
// pipe protocol is what emulators such as DuckStation use. Everything that
// speaks it lives in this file, so a later switch stays contained.)
//
// One background thread: it connects when the player's "Discord status"
// setting is on and an application ID is set, sends the activity, answers
// Discord's pings, and disconnects (which clears the status) when the
// setting goes off. It never touches the game or blocks a frame.
#include "smashing_settings.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <errno.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace {

enum : uint32_t { OP_HANDSHAKE = 0, OP_FRAME = 1, OP_CLOSE = 2, OP_PING = 3, OP_PONG = 4 };

long long process_id() {
#if defined(_WIN32)
    return (long long)GetCurrentProcessId();
#else
    return (long long)getpid();
#endif
}

// ---- one connection to the Discord app ---------------------------------
class Pipe {
public:
    ~Pipe() { close(); }
    bool open() {
        close();
        for (int i = 0; i < 10; ++i) {
#if defined(_WIN32)
            wchar_t name[64];
            _snwprintf(name, 64, L"\\\\.\\pipe\\discord-ipc-%d", i);
            HANDLE h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) { h_ = h; return true; }
#else
            for (const std::string &dir : socket_dirs()) {
                const std::string path = dir + "/discord-ipc-" + std::to_string(i);
                sockaddr_un addr{};
                addr.sun_family = AF_UNIX;
                if (path.size() >= sizeof addr.sun_path) continue;
                std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
                const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
                if (fd < 0) continue;
                if (::connect(fd, (sockaddr *)&addr, sizeof addr) == 0) { fd_ = fd; return true; }
                ::close(fd);
            }
#endif
        }
        return false;
    }
    bool is_open() const {
#if defined(_WIN32)
        return h_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }
    void close() {
#if defined(_WIN32)
        if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
#else
        if (fd_ >= 0) ::close(fd_);
        fd_ = -1;
#endif
        in_.clear();
    }
    bool send(uint32_t op, const std::string &json) {
        std::string frame(8, '\0');
        const uint32_t len = (uint32_t)json.size();
        for (int i = 0; i < 4; ++i) {
            frame[i] = (char)((op >> (8 * i)) & 0xFF);
            frame[4 + i] = (char)((len >> (8 * i)) & 0xFF);
        }
        frame += json;
        return write_all(frame.data(), frame.size());
    }
    // Non-blocking: 1 = a whole frame, 0 = nothing yet, -1 = connection gone.
    int poll(uint32_t &op, std::string &json) {
        if (!fill()) return -1;
        if (in_.size() < 8) return 0;
        uint32_t len = 0;
        op = 0;
        for (int i = 0; i < 4; ++i) {
            op |= (uint32_t)(unsigned char)in_[i] << (8 * i);
            len |= (uint32_t)(unsigned char)in_[4 + i] << (8 * i);
        }
        if (len > (1u << 20)) return -1;  // nonsense from the other end
        if (in_.size() < 8 + (size_t)len) return 0;
        json.assign(in_, 8, len);
        in_.erase(0, 8 + (size_t)len);
        return 1;
    }

private:
#if defined(_WIN32)
    HANDLE h_ = INVALID_HANDLE_VALUE;
    bool write_all(const char *p, size_t n) {
        while (n) {
            DWORD wrote = 0;
            if (!WriteFile(h_, p, (DWORD)n, &wrote, nullptr) || !wrote) return false;
            p += wrote; n -= wrote;
        }
        return true;
    }
    bool fill() {
        DWORD avail = 0;
        if (!PeekNamedPipe(h_, nullptr, 0, nullptr, &avail, nullptr)) return false;
        while (avail) {
            char buf[4096];
            DWORD got = 0;
            const DWORD want = avail < sizeof buf ? avail : (DWORD)sizeof buf;
            if (!ReadFile(h_, buf, want, &got, nullptr) || !got) return false;
            in_.append(buf, got);
            avail -= got;
        }
        return true;
    }
#else
    int fd_ = -1;
    static std::vector<std::string> socket_dirs() {
        std::vector<std::string> base;
        for (const char *env : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
            if (const char *v = std::getenv(env)) if (*v) base.push_back(v);
        base.push_back("/tmp");
        std::vector<std::string> dirs;
        for (const std::string &b : base) {
            dirs.push_back(b);
            dirs.push_back(b + "/app/com.discordapp.Discord");  // Flatpak
            dirs.push_back(b + "/snap.discord");                // Snap
        }
        return dirs;
    }
    bool write_all(const char *p, size_t n) {
        while (n) {
#if defined(MSG_NOSIGNAL)
            const ssize_t wrote = ::send(fd_, p, n, MSG_NOSIGNAL);
#else
            const ssize_t wrote = ::send(fd_, p, n, 0);
#endif
            if (wrote <= 0) { if (wrote < 0 && errno == EINTR) continue; return false; }
            p += wrote; n -= (size_t)wrote;
        }
        return true;
    }
    bool fill() {
        for (;;) {
            char buf[4096];
            const ssize_t got = ::recv(fd_, buf, sizeof buf, MSG_DONTWAIT);
            if (got > 0) { in_.append(buf, (size_t)got); continue; }
            if (got == 0) return false;  // Discord closed it
            if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
            if (errno == EINTR) continue;
            return false;
        }
    }
#endif
    std::string in_;
};

std::string json_string(const char *s) {
    std::string out = "\"";
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        switch (*p) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        default:
            if (*p < 0x20) { char e[8]; std::snprintf(e, sizeof e, "\\u%04x", *p); out += e; }
            else out += (char)*p;
        }
    }
    return out + "\"";
}

// ---- the service ---------------------------------------------------------
class Presence {
public:
    Presence() : start_(std::time(nullptr)), thread_([this] { run(); }) {}
    ~Presence() {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }

private:
    using clock = std::chrono::steady_clock;
    enum State { IDLE, HANDSHAKE, READY };

    void log(const char *what) {
        std::fprintf(stdout, "smashing: discord presence: %s\n", what);
        std::fflush(stdout);
    }

    std::string activity_json() {
        static unsigned nonce = 0;
        char head[160];
        std::snprintf(head, sizeof head,
                      "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\"%u\",\"args\":{\"pid\":%lld,\"activity\":{",
                      ++nonce, process_id());
        std::string j = head;
        j += "\"details\":" + json_string(SMASHING_PRESENCE_DETAILS);
        j += ",\"timestamps\":{\"start\":" + std::to_string((long long)start_) + "}";
        j += ",\"assets\":{\"large_image\":" + json_string(SMASHING_PRESENCE_LARGE_IMAGE) +
             ",\"large_text\":" + json_string(SMASHING_PRESENCE_LARGE_TEXT) + "}";
        j += ",\"instance\":false}}}";
        return j;
    }

    void disconnect(const char *why, int retry_seconds) {
        if (pipe_.is_open() && why) log(why);
        pipe_.close();
        state_ = IDLE;
        next_try_ = clock::now() + std::chrono::seconds(retry_seconds);
    }

    void tick() {
        const char *app = smashing_discord_app_id();
        const bool want = *app && smashing_discord_enabled();
        if (!want) {
            if (pipe_.is_open()) disconnect("off (status cleared)", 0);
            return;
        }
        const auto now = clock::now();
        if (state_ == IDLE) {
            if (now < next_try_) return;
            if (!pipe_.open()) { next_try_ = now + std::chrono::seconds(15); return; }
            const std::string hello = std::string("{\"v\":1,\"client_id\":") + json_string(app) + "}";
            if (!pipe_.send(OP_HANDSHAKE, hello)) { disconnect("handshake failed", 15); return; }
            state_ = HANDSHAKE;
            deadline_ = now + std::chrono::seconds(5);
            return;
        }
        uint32_t op = 0;
        std::string msg;
        for (;;) {
            const int r = pipe_.poll(op, msg);
            if (r < 0) { disconnect("Discord closed the connection", 15); return; }
            if (r == 0) break;
            if (op == OP_PING) { if (!pipe_.send(OP_PONG, msg)) { disconnect("pong failed", 15); return; } }
            else if (op == OP_CLOSE) {
                // Usually a bad application ID: back off rather than hammer.
                log(("closed by Discord: " + msg.substr(0, 200)).c_str());
                disconnect(nullptr, 60);
                return;
            } else if (op == OP_FRAME && state_ == HANDSHAKE &&
                       msg.find("\"READY\"") != std::string::npos) {
                state_ = READY;
                if (!pipe_.send(OP_FRAME, activity_json())) { disconnect("send failed", 15); return; }
                log("connected, status set");
            }
        }
        if (state_ == HANDSHAKE && now > deadline_) disconnect("no answer from Discord", 15);
    }

    void run() {
        while (!stop_) {
            tick();
            for (int i = 0; i < 5 && !stop_; ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        pipe_.close();  // Discord clears the status when the pipe closes
    }

    const std::time_t start_;
    std::atomic<bool> stop_{false};
    Pipe pipe_;
    State state_ = IDLE;
    clock::time_point next_try_{};
    clock::time_point deadline_{};
    std::thread thread_;  // last: starts after every other member exists
};

// Starts with the process; the destructor stops it at exit.
Presence g_presence;

}  // namespace
