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

#ifndef PURIFIER_NAME
#define PURIFIER_NAME "Purifier 4"
#endif
#ifndef PURIFIER_IP
#define PURIFIER_IP ""
#endif
#ifndef PURIFIER_TOKEN
#define PURIFIER_TOKEN ""
#endif
#ifndef PURIFIER_DEVICE_ID
#define PURIFIER_DEVICE_ID 0
#endif
#ifndef PURIFIER_MODEL
#define PURIFIER_MODEL "zhimi.airp.mb5"
#endif
#ifndef WEATHER_TZ
#define WEATHER_TZ "auto"
#endif
#ifndef PRINTER_TLS
#define PRINTER_TLS 0
#endif
#ifndef PRINTER_API_KEY
#define PRINTER_API_KEY ""
#endif
#ifndef PRINTER_CA_CERT
#define PRINTER_CA_CERT ""
#endif
