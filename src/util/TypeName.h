#pragma once

#include <cxxabi.h>

#include <cstdlib>
#include <memory>
#include <regex>
#include <string>
#include <typeinfo>

/**
 * @brief Readable name of the dynamic type of an operator, e.g. "InterSwapNeigh<1, 2>".
 * @param object Object of a polymorphic type
 * @return The demangled type name, without the suffixes of unsigned literals ("1ul" becomes "1")
 */
template <typename T>
std::string typeName(const T& object) {
    int status = 0;
    const std::unique_ptr<char, void (*)(void*)> demangled(
        abi::__cxa_demangle(typeid(object).name(), nullptr, nullptr, &status), std::free
    );
    const std::string name = status == 0 ? demangled.get() : typeid(object).name();
    return std::regex_replace(name, std::regex(R"((\d)ul\b)"), "$1");
}
