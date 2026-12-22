#pragma once
#include <stdexcept>
#include <string>

struct NumberFormatException : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Integer.parseInt: optional sign, then decimal digits only (no spaces), range checked.
int parseInt(const std::wstring& s);

// String.toLowerCase. The second form writes to an existing string to avoid an allocation.
std::wstring toLowerCase(const std::wstring& s);
void toLowerCase(const std::wstring& s, std::wstring& out);
