#include "cs1x/arpeggiator_type.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

int main() {
    using namespace cs1x;

    assert(isCs1xArpeggiatorSelectorInRange(0));
    assert(isCs1xArpeggiatorSelectorInRange(0x1d));
    assert(isCs1xArpeggiatorSelectorInRange(0x1e));
    assert(isCs1xArpeggiatorSelectorInRange(0x1f));
    assert(!isCs1xArpeggiatorSelectorInRange(0x20));
    assert(!isCs1xArpeggiatorSelectorInRange(0x7f));

    const auto* first = findCs1xArpeggiatorTypeInfo(0);
    assert(first != nullptr);
    assert(first->dataListNumber == 1);
    assert(first->name == "UpOct1");
    assert(first->family == Cs1xArpeggiatorPatternFamily::Ascending);
    assert(first->octaveRange == 1);

    // Yamaha's native default is 0x09 and the printed Type List default is
    // UpDwBOct1. This proves that selector values are zero-based versus rows.
    const auto* defaultType = findCs1xArpeggiatorTypeInfo(0x09);
    assert(defaultType != nullptr);
    assert(defaultType->dataListNumber == 10);
    assert(defaultType->name == "UpDwBOct1");
    assert(defaultType->family == Cs1xArpeggiatorPatternFamily::AscendingDescendingB);
    assert(defaultType->octaveRange == 1);

    const auto* last = findCs1xArpeggiatorTypeInfo(29);
    assert(last != nullptr);
    assert(last->dataListNumber == 30);
    assert(last->name == "BassLineD");
    assert(last->family == Cs1xArpeggiatorPatternFamily::SpecialSequence);
    assert(last->octaveRange == 0);

    // 0x1E and 0x1F are legal selector values but are absent from the
    // published 30-row Type List. Do not assign invented names.
    assert(findCs1xArpeggiatorTypeInfo(30) == nullptr);
    assert(findCs1xArpeggiatorTypeInfo(31) == nullptr);
    assert(findCs1xArpeggiatorTypeInfo(32) == nullptr);

    for (std::uint8_t selector = 0; selector < 30; ++selector) {
        const auto* info = findCs1xArpeggiatorTypeInfo(selector);
        assert(info != nullptr);
        assert(info->selectorValue == selector);
        assert(info->dataListNumber == selector + 1);
        assert(!info->name.empty());
    }

    std::cout << "CS1x arpeggiator type catalog tests passed.\n";
}
