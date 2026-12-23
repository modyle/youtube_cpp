#pragma once
// Borrowed, NUL-terminated UTF-16 input. Views expire with the input.
// Validate once before using the accessors. Missing values return nullptr.
extern "C" {
bool tj_valid(const wchar_t* document);
const wchar_t* tj_field(const wchar_t* object, const wchar_t* name);
const wchar_t* tj_first(const wchar_t* array);
const wchar_t* tj_next(const wchar_t* item);
// Returns decoded length, or -1 on overflow or type mismatch. Capacity includes NUL.
int tj_string(const wchar_t* value, wchar_t* output, int capacity);
}
