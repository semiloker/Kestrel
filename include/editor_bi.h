#pragma once

#include "hud_bi.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <string_view>

namespace editor_bi
{
    // Relative to the available space after the panel's dimensions are removed.
    inline int offset(int room, int position, bool farEdge, int margin)
    {
        room = (std::max)(0, room);
        if (position >= 0)
            return (int)(((long long)room * std::clamp(position, 0, 10000) + 5000) / 10000);
        return std::clamp(farEdge ? room - margin : margin, 0, room);
    }

    inline int fraction(int offset, int room)
    {
        return room <= 0 ? 0 : (int)(10000LL * std::clamp(offset, 0, room) / room);
    }

    struct style
    {
        int font = 100;
        int spacing = 0;
        std::array<int, HUD_M_COUNT> colors{};
        style() { colors.fill(-1); }
        bool operator==(const style &) const = default;
        std::string encode() const
        {
            std::string result = std::to_string(font) + "," + std::to_string(spacing);
            for (int rgb : colors)
                result += "," + std::to_string(rgb);
            return result;
        }
    };

    inline bool number(std::string_view s, int lo, int hi, int &out)
    {
        if (s.empty()) return false;
        int n = 0;
        auto r = std::from_chars(s.data(), s.data() + s.size(), n);
        if (r.ec != std::errc() || r.ptr != s.data() + s.size() || n < lo || n > hi)
            return false;
        out = n;
        return true;
    }

    inline bool decodeStyle(std::string_view s, style &out)
    {
        style candidate;
        auto read = [&](int lo, int hi, int &n, bool last) {
            size_t end = s.find(',');
            if ((end == s.npos) != last || !number(s.substr(0, end), lo, hi, n))
                return false;
            if (!last) s.remove_prefix(end + 1);
            return true;
        };
        if (!read(75, 150, candidate.font, false) || !read(0, 12, candidate.spacing, false))
            return false;
        for (int i = 0; i < HUD_M_COUNT; ++i)
            if (!read(-1, 0xffffff, candidate.colors[i], i == HUD_M_COUNT - 1))
                return false;
        out = candidate;
        return true;
    }

    inline bool move(std::vector<int> &order, int source, int target)
    {
        if (source == target) return false;
        auto from = std::find(order.begin(), order.end(), source);
        auto to = std::find(order.begin(), order.end(), target);
        if (from == order.end() || to == order.end()) return false;
        if (from < to) std::rotate(from, from + 1, to + 1);
        else std::rotate(to, from, from + 1);
        return true;
    }

    struct preset
    {
        std::vector<bool> flags;
        bool extended = false;
        style appearance;
        std::vector<int> order;

        std::string encode() const
        {
            std::string text = std::to_string(flags.size()) + ":";
            for (bool bit : flags) text += bit ? '1' : '0';
            text += "|" + appearance.encode() + "|";
            for (size_t i = 0; i < order.size(); ++i)
            {
                if (i) text += ',';
                text += std::to_string(order[i]);
            }
            return text;
        }

        bool parse(const std::string &text, int expected)
        {
            size_t colon = text.find(':');
            int count = 0;
            std::string_view s(text);
            if (s.size() > 4096 || colon == s.npos || !number(s.substr(0, colon), 1, expected, count))
                return false;
            s.remove_prefix(colon + 1);
            if ((count != expected && count != expected - 2 * HUD_M_COUNT) ||
                s.size() < (size_t)count || s.substr(0, count).find_first_not_of("01") != s.npos)
                return false;
            preset candidate;
            for (char digit : s.substr(0, count))
                candidate.flags.push_back(digit == '1');
            s.remove_prefix(count);
            if (!s.empty())
            {
                if (s.front() != '|' || count != expected) return false;
                s.remove_prefix(1);
                size_t divider = s.find('|');
                if (divider == s.npos || !decodeStyle(s.substr(0, divider), candidate.appearance))
                    return false;
                s.remove_prefix(divider + 1);
                if (!hud_parseMetricOrder(std::string(s), candidate.order)) return false;
                candidate.extended = true;
                if (candidate.encode() != text) return false;
            }
            *this = std::move(candidate);
            return true;
        }
    };
}
