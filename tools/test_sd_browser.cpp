#include "system/sd_browser_view.hpp"
#include "system/controls_keyboard.hpp"
#include "fonts/fonts.hpp"
#include <array>
#include <cassert>
#include <cstdlib>
#include <memory>

namespace portaos {

[[noreturn]] void stop(uint32_t) noexcept {
    std::abort();
}

}

namespace {

std::array<std::array<uint8_t, 512>, 25> disk {};

void w16(uint8_t *p, unsigned value) {
    p[0] = value;
    p[1] = value >> 8;
}

bool read(void *, uint32_t sector, uint8_t *out) {
    assert(sector < disk.size());
    std::memcpy(out, disk[sector].data(), 512);
    return true;
}

}

int main() {
    auto *boot = disk[0].data();

    boot[0] = 0xeb;
    boot[510] = 0x55;
    boot[511] = 0xaa;
    w16(boot + 11, 512);
    boot[13] = boot[16] = 1;
    w16(boot + 14, 1);
    w16(boot + 17, 32);
    w16(boot + 19, 5000);
    w16(boot + 22, 20);
    for (unsigned i = 0; i < 20; ++i) {
        auto *p = disk[21 + i / 16].data() + (i % 16) * 32;
        char  name[12];

        std::snprintf(name, sizeof(name), "FILE%04uTXT", i);
        std::memcpy(p, name, 11);
    }
    auto *folder = disk[21].data() + 10 * 32;

    std::memcpy(folder, "APPS       ", 11);
    folder[11] = 16;
    w16(folder + 26, 2);

    lacon::Font               normal(portaos::jetbrains_16), small(portaos::jetbrains_12);
    lacon::Object             root;
    lacon::Group              group;
    portaos::ControlsKeyboard keyboard(group);
    auto                      owner = std::make_unique<portaos::SdBrowserView>();
    auto                     &browser = *owner;
    portaos::Fat              volume(read, nullptr, 5000);

    assert(root.set_size(240, 320));
    assert(portaos::theme::init(normal, small) && root.add_style(portaos::theme::screen));
    assert(volume.mount());
    browser.init(root, group);
    browser.load(volume);

    auto *list = group.focused();
    auto *path = static_cast<lacon::Label *>(root.first_child()->next_sibling());
    auto  press = [&](uint8_t button) {
        assert(keyboard.feed({ button, 1 }));
        assert(keyboard.feed({ button, 0 }));
        if (browser.requested() && !browser.rescan())
            browser.load(volume);
    };

    // Encoder only switches widgets. Up/Down stays inside the list.
    assert(keyboard.feed({ 5, 1 }) && group.focused() != list);
    press(2);
    assert(!browser.requested());
    assert(keyboard.feed({ 5, -1 }) && group.focused() == list);
    for (unsigned i = 0; i < 10; ++i)
        press(2);
    assert(group.focused() == list);
    assert(std::strcmp(static_cast<lacon::Label *>(list->last_child())->text(), "APPS/") == 0);
    press(4);
    assert(std::strcmp(path->text(), "/APPS/") == 0);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "../") == 0);
    press(1);
    assert(std::strcmp(path->text(), "/") == 0);
    // Parent restores selection; Select re-enters the same directory.
    press(4);
    assert(std::strcmp(path->text(), "/APPS/") == 0);
    press(4); // Synthetic .. also returns.
    assert(std::strcmp(path->text(), "/") == 0);
    press(3);
    press(4); // Files have no open action yet.
    assert(std::strcmp(path->text(), "/") == 0);
    assert(keyboard.feed({ 5, 1 }));
    press(4);
    assert(browser.requested() && browser.rescan());
    browser.load(volume);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "FILE0000.TXT") == 0);
    assert(keyboard.feed({ 5, -1 }));
    for (unsigned i = 0; i < 30; ++i)
        press(2);
    assert(std::strcmp(static_cast<lacon::Label *>(list->last_child())->text(), "FILE0019.TXT") == 0);
    for (unsigned i = 0; i < 30; ++i)
        press(3);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "FILE0000.TXT") == 0);

    // Deliberately cyclic directory ancestry is bounded by the UI depth limit.
    std::memcpy(disk[23].data(), folder, 32);
    for (unsigned i = 0; i < 10; ++i)
        press(2);
    press(0);
    for (unsigned i = 1; i < 16; ++i) {
        press(2);
        press(0);
    }
    assert(std::strncmp(path->text(), "...", 3) == 0);
    press(2);
    press(0);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "Path too deep") == 0);
    for (unsigned i = 0; i < 16; ++i)
        press(1);
    assert(std::strcmp(path->text(), "/") == 0);
    // A long directory name is retained for the path, clipped only for display.
    disk[23].fill(0);
    uint8_t sum = 0;

    for (unsigned i = 0; i < 11; ++i)
        sum = uint8_t((sum >> 1) | (sum << 7)) + folder[i];
    for (unsigned i = 0; i < 8; ++i) {
        auto              *p = disk[23].data() + i * 32;
        constexpr unsigned offsets[] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };

        p[0] = (8 - i) | (i == 0 ? 0x40 : 0);
        p[11] = 15;
        p[13] = sum;
        for (unsigned j = 0; j < 13; ++j) {
            const unsigned index = (7 - i) * 13 + j;

            w16(p + offsets[j], index < 100 ? 'L' : index == 100 ? 0
                                                                 : 0xffff);
        }
    }
    std::memcpy(disk[23].data() + 8 * 32, folder, 32);
    press(0);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child()->next_sibling())->text(), "LLLLLLLLLLLLLLLLLL.../") == 0);
    for (unsigned i = 0; i < 10; ++i) {
        press(2);
        press(0);
    }
    press(2);
    press(0);
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "Path too long") == 0);
    for (unsigned i = 0; i < 11; ++i)
        press(1);
    assert(std::strcmp(path->text(), "/") == 0);
    browser.error("No SD card");
    assert(std::strcmp(static_cast<lacon::Label *>(list->first_child())->text(), "No SD card") == 0);

    browser.error("APP returned 42");
    browser.memory(16384, 8192, 8192, 8192);

    auto *memory_row = static_cast<lacon::Label *>(list->first_child()->next_sibling());

    assert(std::strcmp(memory_row->text(), "Heap peak 16384 B") == 0);
    memory_row = static_cast<lacon::Label *>(memory_row->next_sibling());
    assert(std::strcmp(memory_row->text(), "MSP used 8192 B") == 0);
    memory_row = static_cast<lacon::Label *>(memory_row->next_sibling());
    assert(std::strcmp(memory_row->text(), "PSP 8192/8192 B") == 0);

    const char *unchanged = memory_row->text();

    browser.memory(16384, 8192, 8192, 8192);
    assert(memory_row->text() == unchanged);

    // File activation is deferred until dispatch returns; extensions ignore case.
    std::memcpy(disk[21].data(), "LOADTESTAPP", 11);
    disk[21][26] = 4;
    for (uint8_t lowercase : { uint8_t(0), uint8_t(16) }) {
        disk[21][12] = lowercase;
        browser.load(volume);
        for (unsigned i = 0; i < 30; ++i)
            press(3);

        assert(keyboard.feed({ 4, 1 }) && keyboard.feed({ 4, 0 }));

        portaos::Fat::Entry selected;

        assert(browser.take_app(selected) && selected.cluster == 4 && !selected.directory);
        assert(!browser.take_app(selected));
    }

    owner.reset();
    assert(!root.first_child() && !root.last_child() && !group.focused());

    // Repeated close/reopen, including deletion with Select still held.
    for (unsigned i = 0; i < 128; ++i) {
        owner = std::make_unique<portaos::SdBrowserView>();
        owner->init(root, group, true);
        owner->load(volume);
        assert(group.focused() == root.last_child());
        assert(keyboard.feed({ 4, 1 }));

        if (i % 2 == 0) {
            assert(keyboard.feed({ 4, 0 }));
            assert(owner->requested() && owner->rescan());
        }

        owner.reset();
        assert(!root.first_child() && !root.last_child() && !group.focused());
        owner = std::make_unique<portaos::SdBrowserView>();
        owner->init(root, group);
        owner->load(volume);

        if (i % 2 != 0)
            assert(keyboard.feed({ 4, 0 }));

        portaos::Fat::Entry unwanted;

        assert(!owner->requested() && !owner->take_app(unwanted));
        assert(keyboard.feed({ 5, 1 }));
        assert(group.focused() == root.last_child());
        owner.reset();
        assert(!root.first_child() && !group.focused());
    }
}
