#pragma once
#include <atomic>

enum class UiLanguage { English, Vietnamese };
inline std::atomic<UiLanguage> uiLanguage{UiLanguage::English};

inline bool vietnamese() { return uiLanguage == UiLanguage::Vietnamese; }
const char* localized(const char* english, const char* vietnameseText);
const char* tr(const char* value);
