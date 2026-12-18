#include "cs1x/swp00_midi_event_queue.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <atomic>
#include <thread>

using namespace cs1x;

int main() {
    Swp00MidiEventQueue queue;
    Swp00ScheduledMidiEvent event{};

    // Insert out of time order. Events at frame 104 retain their enqueue order.
    Swp00ScheduledMidiEvent noteOn{};
    noteOn.type = Swp00MidiEventType::NoteOn;
    noteOn.absoluteFrame = 108;
    noteOn.midiChannel = 1;
    noteOn.note = 60;
    noteOn.value = 100;
    assert(queue.enqueue(noteOn));

    Swp00ScheduledMidiEvent sustain{};
    sustain.type = Swp00MidiEventType::SustainPedal;
    sustain.absoluteFrame = 104;
    sustain.midiChannel = 1;
    sustain.value = 127;
    assert(queue.enqueue(sustain));

    Swp00ScheduledMidiEvent noteOff{};
    noteOff.type = Swp00MidiEventType::NoteOff;
    noteOff.absoluteFrame = 104;
    noteOff.midiChannel = 1;
    noteOff.note = 60;
    assert(queue.enqueue(noteOff));
    assert(queue.size() == 3);

    // Half-open block [100,108): offset 4 events are emitted; frame 108 is deferred.
    assert(queue.popNextEventInBlock(100, 8, event));
    assert(event.type == Swp00MidiEventType::SustainPedal);
    assert(event.absoluteFrame == 104 && event.sampleOffset == 4 && !event.late);

    assert(queue.popNextEventInBlock(100, 8, event));
    assert(event.type == Swp00MidiEventType::NoteOff);
    assert(event.absoluteFrame == 104 && event.sampleOffset == 4 && !event.late);
    assert(!queue.popNextEventInBlock(100, 8, event));
    assert(queue.size() == 1);

    // The boundary event appears at offset zero in the next block.
    assert(queue.popNextEventInBlock(108, 16, event));
    assert(event.type == Swp00MidiEventType::NoteOn);
    assert(event.sampleOffset == 0 && !event.late);
    assert(queue.empty());

    // Events that arrived late are not lost; they are clamped to block offset zero.
    Swp00ScheduledMidiEvent late{};
    late.type = Swp00MidiEventType::NoteOff;
    late.absoluteFrame = 90;
    late.midiChannel = 2;
    late.note = 64;
    assert(queue.enqueue(late));
    assert(queue.popNextEventInBlock(100, 32, event));
    assert(event.late && event.sampleOffset == 0);

    // Event payload validation is MIDI-range aware.
    late.midiChannel = 16;
    assert(!queue.enqueue(late));
    late.midiChannel = 2;
    late.note = 128;
    assert(!queue.enqueue(late));
    late.note = 64;
    late.absoluteFrame = 101;
    late.type = Swp00MidiEventType::SustainPedal;
    late.value = 128;
    assert(!queue.enqueue(late));
    late.type = Swp00MidiEventType::AllNotesOff;
    late.value = 0;
    late.releaseSpeedByLayer = {{0, 1, 0x80, 0}};
    assert(!queue.enqueue(late));

    // Pitch Bend is a 14-bit event carried as LSB + MSB; Aftertouch uses
    // the normal 7-bit pressure field and Key Aftertouch also carries a key.
    Swp00ScheduledMidiEvent bend{};
    bend.type = Swp00MidiEventType::PitchBend;
    bend.absoluteFrame = 120;
    bend.midiChannel = 3;
    bend.valueLsb = 0x7f;
    bend.value = 0x7f;
    assert(queue.enqueue(bend));

    Swp00ScheduledMidiEvent channelPressure{};
    channelPressure.type = Swp00MidiEventType::ChannelAftertouch;
    channelPressure.absoluteFrame = 121;
    channelPressure.midiChannel = 3;
    channelPressure.value = 100;
    assert(queue.enqueue(channelPressure));

    Swp00ScheduledMidiEvent keyPressure{};
    keyPressure.type = Swp00MidiEventType::KeyAftertouch;
    keyPressure.absoluteFrame = 122;
    keyPressure.midiChannel = 3;
    keyPressure.note = 72;
    keyPressure.value = 127;
    assert(queue.enqueue(keyPressure));

    assert(queue.popNextEventInBlock(120, 8, event));
    assert(event.type == Swp00MidiEventType::PitchBend);
    assert(event.valueLsb == 0x7f && event.value == 0x7f);
    assert(queue.popNextEventInBlock(120, 8, event));
    assert(event.type == Swp00MidiEventType::ChannelAftertouch);
    assert(event.value == 100);
    assert(queue.popNextEventInBlock(120, 8, event));
    assert(event.type == Swp00MidiEventType::KeyAftertouch);
    assert(event.note == 72 && event.value == 127);

    bend.valueLsb = 0x80;
    assert(!queue.enqueue(bend));
    bend.valueLsb = 0x7f;
    bend.value = 0x80;
    assert(!queue.enqueue(bend));
    bend.value = 0x7f;
    bend.releaseSpeedByPart[5] = 0x80;
    bend.type = Swp00MidiEventType::NoteOn;
    bend.note = 60;
    assert(!queue.enqueue(bend)); // Note On velocity-zero adapter must carry valid release values too.

    Swp00ScheduledMidiEvent bankSelect{};
    bankSelect.type = Swp00MidiEventType::ControlChange;
    bankSelect.absoluteFrame = 124;
    bankSelect.midiChannel = 3;
    bankSelect.controller = 0;
    bankSelect.value = 63;
    assert(queue.enqueue(bankSelect));

    Swp00ScheduledMidiEvent program{};
    program.type = Swp00MidiEventType::ProgramChange;
    program.absoluteFrame = 125;
    program.midiChannel = 3;
    program.value = 42;
    assert(queue.enqueue(program));

    assert(queue.popNextEventInBlock(124, 8, event));
    assert(event.type == Swp00MidiEventType::ControlChange);
    assert(event.controller == 0 && event.value == 63);
    assert(queue.popNextEventInBlock(124, 8, event));
    assert(event.type == Swp00MidiEventType::ProgramChange);
    assert(event.value == 42);

    bankSelect.controller = 128;
    assert(!queue.enqueue(bankSelect));
    bankSelect.controller = 0;
    bankSelect.value = 128;
    assert(!queue.enqueue(bankSelect));
    program.value = 128;
    assert(!queue.enqueue(program));

    Swp00ScheduledMidiEvent resetControllers{};
    resetControllers.type = Swp00MidiEventType::ControlChange;
    resetControllers.absoluteFrame = 130;
    resetControllers.midiChannel = 3;
    resetControllers.controller = 121;
    resetControllers.value = 0;
    assert(queue.enqueue(resetControllers));
    assert(queue.popNextEventInBlock(130, 1, event));
    assert(event.controller == 121 && event.value == 0);
    resetControllers.value = 1;
    assert(!queue.enqueue(resetControllers));

    // Fixed capacity is enforced without growing an internal container.
    late.type = Swp00MidiEventType::NoteOn;
    late.releaseSpeedByLayer = {{0, 0, 0, 0}};
    late.note = 60;
    late.value = 100;
    for (std::size_t i = 0; i < Swp00MidiEventQueue::kCapacity; ++i) {
        late.absoluteFrame = 200 + i;
        assert(queue.enqueue(late));
    }
    assert(queue.size() == Swp00MidiEventQueue::kCapacity);
    assert(!queue.enqueue(late));

    queue.clear();
    assert(queue.empty());
    assert(queue.enqueue(noteOn));
    assert(queue.popNextEventInBlock(108, 16, event));
    assert(event.sampleOffset == 0);

    // Exercise repeated ring wrap-around with full refill cycles. Dequeue is
    // O(1) even when the logical timeline spans the end of the backing array.
    queue.clear();
    std::uint64_t expectedFrame = 0;
    for (std::size_t i = 0; i < Swp00MidiEventQueue::kCapacity; ++i) {
        Swp00ScheduledMidiEvent ordered{};
        ordered.type = Swp00MidiEventType::NoteOn;
        ordered.absoluteFrame = expectedFrame + i;
        ordered.midiChannel = 0;
        ordered.note = static_cast<std::uint8_t>(i % 128);
        ordered.value = 100;
        assert(queue.enqueue(ordered));
    }
    for (std::size_t cycle = 0; cycle < 12; ++cycle) {
        const auto blockStart = expectedFrame;
        for (std::size_t i = 0; i < 128; ++i) {
            assert(queue.popNextEventInBlock(blockStart, 128, event));
            assert(event.absoluteFrame == expectedFrame + i);
            assert(event.sampleOffset == i);
        }
        expectedFrame += 128;
        assert(queue.size() == Swp00MidiEventQueue::kCapacity - 128);
        for (std::size_t i = 0; i < 128; ++i) {
            Swp00ScheduledMidiEvent ordered{};
            ordered.type = Swp00MidiEventType::NoteOn;
            // Refill at the end of the current logical timeline. This
            // preserves ordering for both the historical 256-event queue
            // and the expanded 1024-event production queue.
            ordered.absoluteFrame =
                expectedFrame + Swp00MidiEventQueue::kCapacity - 128 + i;
            ordered.midiChannel = 0;
            ordered.note = static_cast<std::uint8_t>((cycle + i) % 128);
            ordered.value = 100;
            assert(queue.enqueue(ordered));
        }
        assert(queue.size() == Swp00MidiEventQueue::kCapacity);
    }
    const auto finalStart = expectedFrame;
    for (std::size_t i = 0; i < Swp00MidiEventQueue::kCapacity; ++i) {
        assert(queue.popNextEventInBlock(
            finalStart, Swp00MidiEventQueue::kCapacity, event));
        assert(event.absoluteFrame == finalStart + i);
    }
    assert(queue.empty());

    // Insertion remains frame-sorted after the head has wrapped, and equal
    // frame events still preserve enqueue order.
    Swp00ScheduledMidiEvent wrappedLate = noteOn;
    wrappedLate.absoluteFrame = 9000;
    assert(queue.enqueue(wrappedLate));
    Swp00ScheduledMidiEvent wrappedEarly = sustain;
    wrappedEarly.absoluteFrame = 8999;
    assert(queue.enqueue(wrappedEarly));
    assert(queue.popNextEventInBlock(8999, 2, event));
    assert(event.type == Swp00MidiEventType::SustainPedal);
    assert(queue.popNextEventInBlock(8999, 2, event));
    assert(event.type == Swp00MidiEventType::NoteOn);

    // SPSC ingress is a separate FIFO for a producer thread. Peek does not
    // consume, backpressure is explicit, and repeated wrap preserves FIFO.
    Swp00MidiEventSpscQueue ingress;
    assert(ingress.emptyApprox());
    Swp00ScheduledMidiEvent ingressEvent{};
    ingressEvent.type = Swp00MidiEventType::NoteOn;
    ingressEvent.midiChannel = 2;
    ingressEvent.note = 48;
    ingressEvent.value = 90;
    for (std::size_t i = 0; i < Swp00MidiEventSpscQueue::kCapacity; ++i) {
        ingressEvent.absoluteFrame = 500 + i;
        ingressEvent.note = static_cast<std::uint8_t>(i % 128);
        assert(ingress.enqueue(ingressEvent));
    }
    assert(ingress.sizeApprox() == Swp00MidiEventSpscQueue::kCapacity);
    assert(!ingress.enqueue(ingressEvent)); // producer sees full ring
    assert(ingress.peek(event));
    assert(event.absoluteFrame == 500 && event.note == 0);
    assert(ingress.sizeApprox() == Swp00MidiEventSpscQueue::kCapacity);

    for (std::size_t i = 0; i < 128; ++i) {
        assert(ingress.dequeue(event));
        assert(event.absoluteFrame == 500 + i);
        assert(event.note == i % 128);
    }
    for (std::size_t i = 0; i < 128; ++i) {
        ingressEvent.absoluteFrame =
            500 + Swp00MidiEventSpscQueue::kCapacity + i;
        ingressEvent.note = static_cast<std::uint8_t>((i + 17) % 128);
        assert(ingress.enqueue(ingressEvent));
    }
    assert(ingress.sizeApprox() == Swp00MidiEventSpscQueue::kCapacity);
    for (std::size_t i = 128;
         i < Swp00MidiEventSpscQueue::kCapacity; ++i) {
        assert(ingress.dequeue(event));
        assert(event.absoluteFrame == 500 + i);
        assert(event.note == i % 128);
    }
    for (std::size_t i = 0; i < 128; ++i) {
        assert(ingress.dequeue(event));
        assert(event.absoluteFrame ==
               500 + Swp00MidiEventSpscQueue::kCapacity + i);
        assert(event.note == (i + 17) % 128);
    }
    assert(ingress.emptyApprox());
    assert(!ingress.dequeue(event));

    // Exercise the actual producer/consumer memory-ordering contract.
    Swp00MidiEventSpscQueue concurrentIngress;
    std::atomic<bool> producerFinished{false};
    constexpr std::uint64_t concurrentEventCount = 50000;
    std::thread producer([&] {
        Swp00ScheduledMidiEvent packet{};
        packet.type = Swp00MidiEventType::NoteOn;
        packet.midiChannel = 0;
        packet.value = 90;
        for (std::uint64_t i = 0; i < concurrentEventCount; ++i) {
            packet.absoluteFrame = i;
            packet.note = static_cast<std::uint8_t>(i % 128);
            while (!concurrentIngress.enqueue(packet))
                std::this_thread::yield();
        }
        producerFinished.store(true, std::memory_order_release);
    });
    std::thread consumer([&] {
        Swp00ScheduledMidiEvent packet{};
        std::uint64_t expected = 0;
        while (expected < concurrentEventCount) {
            if (!concurrentIngress.dequeue(packet)) {
                std::this_thread::yield();
                continue;
            }
            assert(packet.absoluteFrame == expected);
            assert(packet.note == expected % 128);
            assert(packet.value == 90);
            ++expected;
        }
    });
    producer.join();
    consumer.join();
    assert(producerFinished.load(std::memory_order_acquire));
    assert(concurrentIngress.emptyApprox());

    std::cout << "SWP00 MIDI event queue tests passed.\n";
    return 0;
}
