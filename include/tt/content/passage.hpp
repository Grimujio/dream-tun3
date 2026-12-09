#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>

namespace tt {
enum class Passage : uint8_t { Blocked, Open, Conditional };

inline const char* passageName(Passage value) {
    switch(value) {
    case Passage::Blocked: return "blocked";
    case Passage::Open: return "open";
    case Passage::Conditional: return "conditional";
    }
    throw std::runtime_error("Unknown terrain passage");
}

inline Passage parsePassage(const std::string& value) {
    if(value == "blocked") return Passage::Blocked;
    if(value == "open") return Passage::Open;
    if(value == "conditional") return Passage::Conditional;
    throw std::runtime_error("Unknown terrain passage: " + value);
}
} // namespace tt
