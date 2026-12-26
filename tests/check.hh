#pragma once
#include <cstdio>

inline int g_failures = 0;
#define CHECK(condition)                                               \
  do {                                                                 \
    if (!(condition)) {                                                \
      ++g_failures;                                                    \
      std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition);      \
    }                                                                  \
  } while (false)

void test_endings();
void test_radar();
void test_paths();
void test_coats();
void test_preferences();
void test_util();
void test_game_cursor();
void test_locales();
void test_look();
void test_ui();
void test_ui_states();
void test_ui_jumps();
void test_ui_cursor();
void test_ui_cursor_rest();
