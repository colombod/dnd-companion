#pragma once

namespace ui {
enum class Language { English, Italian, Spanish };
Language language();
const char *code();
void loadLanguage();
unsigned loadBrightness();
bool saveBrightness(unsigned level);
bool setLanguage(const char *code);
const char *tr(const char *english);
}
