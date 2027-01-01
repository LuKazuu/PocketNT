#pragma once
// Code page conversion from the Windows NLS tables (System32\C_<cp>.NLS), plus UTF-8.
#include <string>

#include "nt.hpp"

namespace pn {

std::u16string cp_to_utf16(u32 cp, const std::string& bytes);
std::string cp_from_utf16(u32 cp, const std::u16string& text);
// Length in bytes of the character starting at s[0] in code page cp (1 or 2; UTF-8 up to 4).
size_t cp_char_len(u32 cp, const unsigned char* s, size_t avail);
// Whether characters are of one or two bytes, as in those of Chinese, Japanese and Korean.
bool cp_double_byte(u32 cp);

// A language Windows is installed in, or that programs are told they run in.
struct Language {
    const char16_t* name;  // of its directories, as in ja-JP
    u16 lcid;
    u16 acp, oemcp;
    const char16_t* ui_font = u"Segoe UI";  // of the old "System" font
    const char* fallback = "msyh.ttc";      // the font for characters the others do not have
    const char* lang3 = nullptr;            // sLanguage in the registry, where it is known
};
// The one System32 has the resources of; English besides another does not count.
const Language& installed_language();
// The language of this name (ja-JP, in any case), or nullptr when there is none in the table.
const Language* language_named(const std::string& name);
// Programs may be told they run in another language than the installed one, as a locale
// emulator does on Windows: --locale or POCKETNT_LOCALE. Set once at the start, before any
// program; the installed language's resources and keyboard stay as they are.
void set_locale_override(const Language* language);
const Language* locale_override();  // nullptr when programs run in the installed language
const Language& effective_language();  // the override, or the installed language
// Whether System32 has the table of this code page (C_<cp>.NLS).
bool nls_table_present(u32 cp);

}  // namespace pn
