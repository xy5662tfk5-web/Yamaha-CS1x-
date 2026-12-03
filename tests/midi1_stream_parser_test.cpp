#include "cs1x/midi1_byte_stream_parser.hpp"

#include <cassert>
#include <cstdint>
#include <vector>

namespace {
using cs1x::Midi1ByteStreamParser;
using cs1x::Midi1ChannelMessage;

template <std::size_t N>
void feed(Midi1ByteStreamParser& parser,
          const std::uint8_t (&bytes)[N],
          std::vector<Midi1ChannelMessage>& output) {
    parser.consume(bytes, N, [&output](std::uint8_t status,
                                       std::uint8_t data1,
                                       std::uint8_t data2) {
        output.push_back({status, data1, data2});
    });
}
}

int main() {
    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t bytes[] = {
            0x90, 60, 100, 0x80, 60, 0, 0xB2, 7, 99,
            0xC3, 12, 0xD4, 55, 0xE5, 0, 64, 0xA6, 61, 32
        };
        feed(parser, bytes, messages);
        assert(messages.size() == 7);
        assert(messages[0].status == 0x90 && messages[0].data1 == 60 && messages[0].data2 == 100);
        assert(messages[1].status == 0x80 && messages[1].data1 == 60 && messages[1].data2 == 0);
        assert(messages[2].status == 0xB2 && messages[2].data1 == 7 && messages[2].data2 == 99);
        assert(messages[3].status == 0xC3 && messages[3].data1 == 12 && messages[3].data2 == 0);
        assert(messages[4].status == 0xD4 && messages[4].data1 == 55 && messages[4].data2 == 0);
        assert(messages[5].status == 0xE5 && messages[5].data1 == 0 && messages[5].data2 == 64);
        assert(messages[6].status == 0xA6 && messages[6].data1 == 61 && messages[6].data2 == 32);
    }

    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t first[] = {0x90, 60};
        const std::uint8_t second[] = {0xF8, 100, 61, 110, 0xFF, 62, 120};
        feed(parser, first, messages);
        assert(messages.empty());
        feed(parser, second, messages);
        assert(messages.size() == 3);
        assert(messages[0].data1 == 60 && messages[0].data2 == 100);
        assert(messages[1].data1 == 61 && messages[1].data2 == 110);
        assert(messages[2].data1 == 62 && messages[2].data2 == 120);
    }

    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t sysexStart[] = {0xF0, 0x90, 60};
        const std::uint8_t sysexEndAndNote[] = {100, 0xF7, 0x90, 64, 127};
        feed(parser, sysexStart, messages);
        assert(parser.inSysEx());
        feed(parser, sysexEndAndNote, messages);
        assert(!parser.inSysEx());
        assert(messages.size() == 1);
        assert(messages[0].status == 0x90 && messages[0].data1 == 64 && messages[0].data2 == 127);
    }

    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t bytes[] = {0x90, 60, 100, 0xF1, 1, 61, 110};
        feed(parser, bytes, messages);
        assert(messages.size() == 1);
        assert(parser.runningStatus() == 0);
    }

    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t bytes[] = {60, 100, 0xF2, 1, 2, 61, 110, 0x90, 62, 120};
        feed(parser, bytes, messages);
        assert(messages.size() == 1);
        assert(messages[0].status == 0x90 && messages[0].data1 == 62);
    }

    {
        Midi1ByteStreamParser parser;
        std::vector<Midi1ChannelMessage> messages;
        const std::uint8_t partial[] = {0xC2};
        const std::uint8_t completion[] = {7};
        feed(parser, partial, messages);
        assert(messages.empty());
        feed(parser, completion, messages);
        assert(messages.size() == 1);
        assert(messages[0].status == 0xC2 && messages[0].data1 == 7 && messages[0].data2 == 0);
        parser.reset();
        assert(parser.runningStatus() == 0 && !parser.inSysEx());
    }

    return 0;
}
