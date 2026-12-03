/*
 * Copyright (C) 2026 Belousov Oleg aka R1CBU
 *
 * This file is part of PortaOS.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street,
 * Boston, MA 02110-1301, USA.
 */

#pragma once

#include "theme.hpp"
#include "storage/fat.hpp"
#include "platform/lpc4320/platform.hpp"
#include "core/group.hpp"
#include "widgets/label.hpp"
#include "widgets/button.hpp"
#include <cstdio>
#include <cstring>
#include <new>

namespace portaos {

// One focusable list, nine reusable rows, bounded directory history.

class SdBrowserView {
  public:
    SdBrowserView() = default;
    SdBrowserView(const SdBrowserView &) = delete;
    SdBrowserView &operator=(const SdBrowserView &) = delete;

    // Root, group and input must outlive the view. Destroy outside event dispatch.
    ~SdBrowserView() {
        delete retry_;
        delete list_;
        delete path_label_;
        delete title_;
    }

    void init(lacon::Object &root, lacon::Group &group, bool rescan_focus = false) {
        check(!title_);

        std::strcpy(path_, "/");
        request_ = rescan_ = true;

        title_ = label(root, "PortaOS de R1CBU", 8, 8, 224, 22, &theme::title);
        path_label_ = label(root, "/", 8, 34, 224, 18, &theme::small);

        list_ = new (std::nothrow) lacon::Button(&root);
        check(list_ && list_->set_position(8, 60) && list_->set_size(224, 216));
        check(list_->add_event_handler<&SdBrowserView::event>(lacon::EventCode::Key, this));
        check(list_->add_event_handler<&SdBrowserView::event>(lacon::EventCode::Clicked, this));
        check(list_->add_event_handler<&SdBrowserView::event>(lacon::EventCode::Focused, this));
        check(list_->add_event_handler<&SdBrowserView::event>(lacon::EventCode::Defocused, this));

        for (unsigned i = 0; i < Rows; ++i) {
            rows_[i] = label(*list_, "", 0, i * 24, 224, 24);
            check(rows_[i]->add_style(theme::row, { lacon::Part::Main, lacon::State::Checked }));
            check(rows_[i]->add_style(theme::focus, { lacon::Part::Main, lacon::State::Checked | lacon::State::Focused }));
        }

        retry_ = new (std::nothrow) lacon::Button(&root);
        check(retry_ && retry_->set_position(76, 282) && retry_->set_size(88, 30));
        check(retry_->add_style(theme::button) && retry_->add_style(theme::focus, { lacon::Part::Main, lacon::State::Focused }) && retry_->add_style(theme::pressed, { lacon::Part::Main, lacon::State::Pressed }));
        check(retry_->add_event_handler<&SdBrowserView::event>(lacon::EventCode::Clicked, this));
        label(*retry_, "Rescan", 4, 6, 80, 18);
        check(group.add(*list_) && group.add(*retry_) && group.focus(rescan_focus ? *retry_ : *list_));
    }

    bool take_app(Fat::Entry &file) noexcept {
        if (!app_)
            return false;

        file = entries_[selected_ - first_];
        app_ = false;
        return true;
    }

    bool requested() const noexcept {
        return request_;
    }

    bool rescan() const noexcept {
        return rescan_;
    }

    void load(Fat &volume) {
        request_ = rescan_ = false;

        const bool parent = depth_ && !first_;
        size_t     found = 0;

        count_ = 0;

        if (!volume.list(first_ - (depth_ && first_ ? 1 : 0), entries_ + (parent ? 1 : 0), Rows - (parent ? 1 : 0), found, more_, cluster_)) {
            error(volume.error_text());
            return;
        }

        if (parent) {
            entries_[0] = {};
            std::strcpy(entries_[0].name, "..");
            entries_[0].directory = true;
        }

        count_ = found + (parent ? 1 : 0);
        draw();
    }

    void error(const char *text) {
        request_ = rescan_ = more_ = false;
        count_ = 0;
        draw();
        check(rows_[0]->set_text(text));
    }

  private:
    static constexpr unsigned Rows = 9, Depth = 16;

    struct Frame {
        uint32_t cluster, selected, first;
        size_t   length;
    };

    static void check(bool value) {
        if (!value)
            portaos::stop(0xe004);
    }

    static lacon::Label *label(lacon::Object &parent, const char *text, int x, int y, int width, int height, const lacon::Style *style = nullptr) {
        auto *item = new (std::nothrow) lacon::Label(&parent);

        check(item && item->set_position(x, y) && item->set_size(width, height) && item->set_text(text));

        if (style)
            check(item->add_style(*style));

        check(item->set_long_mode(lacon::LabelLongMode::Clip));
        return item;
    }

    void highlight() {
        for (unsigned i = 0; i < Rows; ++i) {
            const bool selected = i < count_ && first_ + i == selected_;
            const bool focused = (uint16_t(list_->state()) & uint16_t(lacon::State::Focused)) != 0;

            if (rows_[i])
                check(rows_[i]->set_state(selected ? (focused ? lacon::State::Checked | lacon::State::Focused : lacon::State::Checked) : lacon::State::Default));
        }
    }

    void draw() {
        const size_t length = std::strlen(path_);
        char         shown[32];

        if (length > 31)
            std::snprintf(shown, sizeof(shown), "...%s", path_ + length - 28);
        else
            std::strcpy(shown, path_);

        check(path_label_->set_text(shown));

        for (unsigned i = 0; i < Rows; ++i) {
            char text[23] {};

            if (i < count_) {
                const bool   dir = entries_[i].directory;
                const size_t available = dir ? 21 : 22;

                if (std::strlen(entries_[i].name) > available)
                    std::snprintf(text, sizeof(text), "%.*s...%s", int(available - 3), entries_[i].name, dir ? "/" : "");
                else
                    std::snprintf(text, sizeof(text), "%.*s%s", int(available), entries_[i].name, dir ? "/" : "");
            }
            check(rows_[i]->set_text(text));
        }

        if (!count_)
            check(rows_[0]->set_text("(empty)"));
        highlight();
    }

    void parent() {
        if (!depth_)
            return;

        const Frame &frame = history_[--depth_];

        cluster_ = frame.cluster;
        selected_ = frame.selected;
        first_ = frame.first;
        path_[frame.length] = 0;
        request_ = true;
    }

    void enter() {
        if (selected_ < first_ || selected_ - first_ >= count_)
            return;

        if (depth_ && !selected_) {
            parent();
            return;
        }

        const auto &entry = entries_[selected_ - first_];

        if (!entry.directory) {
            const size_t length = std::strlen(entry.name);

            if (length >= 4) {
                const char *suffix = entry.name + length - 4;

                app_ = suffix[0] == '.' && (suffix[1] == 'a' || suffix[1] == 'A') &&
                       (suffix[2] == 'p' || suffix[2] == 'P') && (suffix[3] == 'p' || suffix[3] == 'P');
            }
            return;
        }

        if (entry.cluster < 2) {
            error("Invalid directory");
            return;
        }

        if (depth_ == Depth) {
            error("Path too deep");
            return;
        }

        const size_t length = std::strlen(path_);

        if (length + std::strlen(entry.name) + 2 > sizeof(path_)) {
            error("Path too long");
            return;
        }

        history_[depth_++] = { cluster_, selected_, first_, length };
        std::snprintf(path_ + length, sizeof(path_) - length, "%s/", entry.name);
        cluster_ = entry.cluster;
        selected_ = first_ = 0;
        request_ = true;
    }

    void event(lacon::Event &event) {
        if (event.code() == lacon::EventCode::Focused || event.code() == lacon::EventCode::Defocused) {
            highlight();
            return;
        }

        if (event.target() == retry_) {
            cluster_ = selected_ = first_ = depth_ = 0;
            std::strcpy(path_, "/");
            request_ = rescan_ = true;
            return;
        }

        if (event.code() == lacon::EventCode::Clicked) {
            enter();
            return;
        }

        const auto key = lacon::Key(event.key());

        if (key == lacon::Key::Left)
            parent();
        else if (key == lacon::Key::Right)
            enter();
        else if (key == lacon::Key::Up && selected_) {
            --selected_;

            if (selected_ < first_) {
                first_ = selected_;
                request_ = true;
            }
        } else if (key == lacon::Key::Down && count_ && (selected_ + 1 < first_ + count_ || more_)) {
            ++selected_;

            if (selected_ >= first_ + Rows) {
                ++first_;
                request_ = true;
            }
        }

        if (!request_)
            highlight();
    }

    lacon::Label  *title_ = nullptr, *path_label_ = nullptr, *rows_[Rows] {};
    lacon::Button *list_ = nullptr, *retry_ = nullptr;
    Fat::Entry     entries_[Rows] {};
    Frame          history_[Depth] {};
    char           path_[1024] {};
    uint32_t       cluster_ = 0, selected_ = 0, first_ = 0;
    size_t         count_ = 0;
    unsigned       depth_ = 0;
    bool           more_ = false, request_ = false, rescan_ = false, app_ = false;
};

}
