// ---------------------------------------------------------------------------
//  ui_strings.h  -  Chinese labels when a CJK font was found, ASCII otherwise
// ---------------------------------------------------------------------------
#ifndef UI_STRINGS_H
#define UI_STRINGS_H

extern bool g_cjk;

static inline const char* T(const char* zh, const char* en) { return g_cjk ? zh : en; }

#endif // UI_STRINGS_H
