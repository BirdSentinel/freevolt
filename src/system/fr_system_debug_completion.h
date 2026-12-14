#pragma once
#include <algorithm>
#include <cwctype>
#include <sstream>
#include <string>
#include <vector>

namespace fr::debug {
inline constexpr const char* pickupNames[] = {
    "shockwave", "firework", "fireworks", "bomb", "waterbomb", "electropulse",
    "oil", "ball", "turbo", "clone", "global", "whirlpool"};

struct Completion {
    std::wstring prefix, suffix;
    std::vector<std::wstring> values;
};

inline Completion complete(const std::wstring& text, size_t caret,
                           const std::vector<std::wstring>& cars) {
    Completion result;
    caret = std::min(caret, text.size());
    size_t begin = caret, end = caret;
    while (begin && !iswspace(text[begin - 1]))
        --begin;
    while (end < text.size() && !iswspace(text[end]))
        ++end;
    result.prefix = text.substr(0, begin);
    result.suffix = text.substr(end);
    std::wistringstream stream(result.prefix);
    std::vector<std::wstring> args;
    for (std::wstring arg; stream >> arg;)
        args.push_back(arg);
    const auto query = text.substr(begin, caret - begin);
    auto add = [&](const std::wstring& candidate) {
        if (query.size() <= candidate.size() &&
            std::equal(query.begin(), query.end(), candidate.begin(),
                       [](wchar_t a, wchar_t b) { return towlower(a) == towlower(b); }))
            result.values.push_back(candidate);
    };
    if (args.empty()) {
        if (query.empty() || query[0] != L'/')
            return result;
        for (auto command : {L"/help", L"/vehicles", L"/switchvehicle", L"/pickup", L"/pickups", L"/finishrace",
                             L"/botdebug", L"/noclip", L"/freecam", L"/bots", L"/addbot",
                             L"/removebot", L"/botpickup", L"/botpaths", L"/botpickups", L"/clear"})
            add(command);
        return result;
    }
    const auto& verb = args[0];
    const auto position = args.size();
    if ((verb == L"/switchvehicle" || verb == L"/switchcar") && position == 1) {
        for (const auto& car : cars)
            add(car);
    } else if ((verb == L"/pickup" && position == 1) ||
               (verb == L"/botpickup" && position == 2)) {
        for (const auto* name : pickupNames) {
            const std::string ascii(name);
            add(std::wstring(ascii.begin(), ascii.end()));
        }
    } else if (position == 1 && (verb == L"/noclip" || verb == L"/freecam" ||
                                verb == L"/botpaths" || verb == L"/botpickups" || verb == L"/botdebug")) {
        add(L"on");
        add(L"off");
        if (verb == L"/botdebug") {
            add(L"nav");
            add(L"paths");
        }
    } else if (position == 1 && verb == L"/removebot") {
        add(L"all");
    }
    return result;
}
} // namespace fr::debug
