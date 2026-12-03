#pragma once

enum class UiLanguage { English, Vietnamese };
inline UiLanguage uiLanguage = UiLanguage::English;

inline bool vietnamese() { return uiLanguage == UiLanguage::Vietnamese; }
const char* tr(const char* value);
