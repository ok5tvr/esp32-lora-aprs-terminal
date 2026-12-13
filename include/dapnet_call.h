#pragma once

#include <cstddef>
#include <cstdio>

namespace Dapnet {

constexpr std::size_t MaxText = 80;
constexpr std::size_t PayloadCapacity = 400;
constexpr char Endpoint[] = "https://hampager.de/api/calls";

inline bool ascii(const char* text, std::size_t maxLength, bool identifier = false) {
    std::size_t length = 0;
    bool nonSpace = false;
    for (; text[length]; ++length) {
        const unsigned char c = text[length];
        if (length == maxLength || c < ' ' || c > '~') return false;
        if (identifier && !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            (c >= '0' && c <= '9') || c == '-')) return false;
        nonSpace |= c != ' ';
    }
    return nonSpace;
}

inline bool makePayload(const char* recipient, const char* group, const char* text,
                        char (&output)[PayloadCapacity]) {
    if (!ascii(recipient, 32, true) || !ascii(group, 32, true) || !ascii(text, MaxText)) return false;
    char escaped[MaxText * 2 + 1] = {};
    std::size_t offset = 0;
    for (const char* c = text; *c; ++c) {
        if (*c == '"' || *c == '\\') escaped[offset++] = '\\';
        escaped[offset++] = *c;
    }
    const int size = std::snprintf(output, sizeof(output),
        "{\"text\":\"%s\",\"callSignNames\":[\"%s\"],"
        "\"transmitterGroupNames\":[\"%s\"],\"emergency\":false}",
        escaped, recipient, group);
    return size > 0 && static_cast<std::size_t>(size) < sizeof(output);
}

}  // namespace Dapnet
