#pragma once

#if __has_include("config.h")
#include "config.h"
#define DESKBUDDY_CUSTOM_CONFIG 1
#else
#include "config.h.example"
#define DESKBUDDY_CUSTOM_CONFIG 0
#endif

#ifndef GITHUB_OWNER
#define GITHUB_OWNER "btanh258"
#endif

#ifndef GITHUB_REPO
#define GITHUB_REPO "DeskBuddy"
#endif
