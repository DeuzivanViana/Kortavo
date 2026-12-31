// The colors of a green screen, and the numbers that go with each way to compare them.
#pragma once

#include "timeline/look.h"

namespace kortavo::edit {

using Key = timeline::ChromaKeyOf<timeline::Animated>;

// The first one is always there.
size_t keyColorCount(const Key& key);
Color keyColor(const Key& key, size_t place);
// Sets one that is there, or adds one right after the last. The first one also chooses the way: a grey wall has only its
// brightness, and light of a warm wall is not taken off, as skin has it too.
void setKeyColor(Key& key, size_t place, Color color);
// Not the only one.
void removeKeyColor(Key& key, size_t place);

// With the numbers this way begins with. Numbers that keyframes move stay.
void setKeyMethod(Key& key, timeline::KeyMethod method);

}  // namespace kortavo::edit
