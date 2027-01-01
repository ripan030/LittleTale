#include "narration/sentences.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>

namespace littletales::narration {

namespace {

using std::string_view;

// Closing and opening quotes and brackets: " ' ) ] and the curly ones
constexpr std::array<string_view, 6> kClosers{"\"", "'", ")", "]", "\u201D", "\u2019"};
constexpr std::array<string_view, 6> kOpeners{"\"", "'", "(", "[", "\u201C", "\u2018"};
// . ! ? ellipsis and the Hindi full stop
constexpr std::array<string_view, 5> kEnders{".", "!", "?", "\u2026", "\u0964"};
constexpr std::array<string_view, 5> kTitles{"Mr.", "Mrs.", "Ms.", "Dr.", "St."};

bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

string_view withoutOpeners(string_view word) {
    for (bool found = true; found;) {
        found = false;
        for (const auto opener : kOpeners) {
            if (word.starts_with(opener)) {
                word.remove_prefix(opener.size());
                found = true;
            }
        }
    }
    return word;
}

bool endsSentence(string_view word) {
    for (bool found = true; found;) {
        found = false;
        for (const auto closer : kClosers) {
            if (word.ends_with(closer)) {
                word.remove_suffix(closer.size());
                found = true;
            }
        }
    }
    if (std::ranges::find(kTitles, withoutOpeners(word)) != kTitles.end()) return false;
    return std::ranges::any_of(kEnders, [word](string_view end) { return word.ends_with(end); });
}

// Whether a sentence may start with this word: not with a small letter, and not
// with punctuation alone, which cannot be spoken
bool startsSentence(string_view word) {
    word = withoutOpeners(word);
    if (word.empty()) return false;
    const auto first = static_cast<unsigned char>(word.front());
    if (std::islower(first)) return false;
    return std::ranges::any_of(word, [](char c) {
        const auto byte = static_cast<unsigned char>(c);
        // Digits, letters, and the first bytes of accented and Devanagari letters
        return std::isalnum(byte) || (byte >= 0xC3 && byte <= 0xE0);
    });
}

}  // namespace

std::string tidied(const std::string& text) {
    std::string result;
    bool gap = false;
    for (const char c : text) {
        if (space(c)) {
            gap = !result.empty();
        } else {
            if (gap) result += ' ';
            gap = false;
            result += c;
        }
    }
    return result;
}

std::vector<std::string> sentences(const std::string& paragraph) {
    const std::string text = tidied(paragraph);
    const string_view all = text;
    std::vector<std::string> result;
    std::size_t begin = 0;
    for (auto at = all.find(' '); at != string_view::npos; at = all.find(' ', at + 1)) {
        const auto before = all.rfind(' ', at - 1);
        const auto wordStart = before == string_view::npos ? 0 : before + 1;
        const auto after = all.find(' ', at + 1);
        if (endsSentence(all.substr(wordStart, at - wordStart)) &&
            startsSentence(all.substr(at + 1, after - at - 1))) {
            result.emplace_back(all.substr(begin, at - begin));
            begin = at + 1;
        }
    }
    if (begin < all.size()) result.emplace_back(all.substr(begin));
    return result;
}

}  // namespace littletales::narration
