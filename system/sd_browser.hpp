#pragma once

namespace lacon {

class Object;
class Font;
class Display;

}

[[noreturn]] void sd_browser(lacon::Object &root, lacon::Font &font, lacon::Display &display);
