#pragma once
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <utility>

namespace Coop
{
// Game thread only. Text is in the Latin-1 subset of the overlay font.
struct Chat
{
    static constexpr size_t Limit = 160;
    static constexpr uint32_t Message = 0x31484354, Ack = 0x31414354;
    enum class State { Incoming, Pending, Delivered, Failed, Local };
    struct Line
    {
        std::string text;
        State state;
        uint32_t id;
        uint64_t time;
    };
    std::deque<Line> lines;
    std::string draft;
    bool playing = false, connected = false, editing = false;
    uint32_t peer = 0, sent = 0, received = 0;
    uint64_t now = 0, retry = 0;

    static bool Printable(unsigned c)
    {
        return (c >= 32 && c <= 126) || (c >= 161 && c <= 255 && c != 173);
    }

    void Cancel()
    {
        editing = false;
        draft.clear();
    }

    void Update(uint64_t time, uint32_t session, bool online, bool inGame)
    {
        now = time;
        if (peer != session)
        {
            // Keep the host's draft when the first partner arrives. Lines
            // typed before joining are local and never enter the send queue.
            if (peer)
            {
                lines.clear();
                Cancel();
            }
            received = 0;
            peer = session;
            retry = 0;
        }
        connected = online && peer;
        playing = inGame;
        if (!playing) Cancel();
        for (auto& line : lines)
            if (line.state == State::Pending && now-line.time >= 8000)
            {
                line.state = State::Failed;
                line.time = now;
            }
    }

    void Add(Line line)
    {
        if (lines.size() >= 32) lines.pop_front();
        lines.push_back(std::move(line));
    }

    void Submit()
    {
        if (!editing) return;
        auto start = draft.find_first_not_of(' ');
        if (start != std::string::npos)
        {
            if (!++sent) ++sent;
            Add({draft.substr(start,draft.find_last_not_of(' ')-start+1),
                 connected ? State::Pending : State::Local,sent,now});
        }
        Cancel();
    }

    const Line* Due()
    {
        if (!connected || now < retry) return nullptr;
        for (const auto& line : lines)
            if (line.state == State::Pending)
            {
                retry = now+240;
                return &line;
            }
        return nullptr;
    }

    void Confirm(uint32_t id)
    {
        for (auto& line : lines)
            if (line.state == State::Pending && line.id == id)
            {
                line.state = State::Delivered;
                retry = 0;
                break;
            }
    }

    bool Receive(uint32_t id, std::string_view text, uint64_t time)
    {
        if (!id || text.empty() || text.size() > Limit || text.find_first_not_of(' ') == text.npos) return false;
        for (unsigned char c : text) if (!Printable(c)) return false;
        if (received && int32_t(id-received) <= 0) return id == received; // lost acknowledgement
        received = id;
        Add({std::string(text),State::Incoming,id,time});
        return true;
    }
};
inline Chat chat;
}
