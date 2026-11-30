#pragma once

#include <cstdint>

extern uint32_t lcd_flush_cycles;

namespace lacon {

class Object;
class Font;
class Display;

}

[[noreturn]] void input_test(lacon::Object &root, lacon::Font &font, lacon::Display &display);
