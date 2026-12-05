#pragma once
#include "wm_strings_en.h"

// WiFiManager 2.0.17 requests these templates when serving each page.
const char* localized(const char* english, const char* vietnameseText);

#define HTTP_HEAD_START localized(\
    "<!DOCTYPE html><html lang='en'><head><meta name='format-detection' content='telephone=no'><meta charset='UTF-8'><meta  name='viewport' content='width=device-width,initial-scale=1,user-scalable=no'/><title>{v}</title>", \
    "<!DOCTYPE html><html lang='vi'><head><meta name='format-detection' content='telephone=no'><meta charset='UTF-8'><meta  name='viewport' content='width=device-width,initial-scale=1,user-scalable=no'/><title>{v}</title>")
#define S_titlewifisaved localized(\
    "Wi-Fi details saved", \
    "Đã lưu thông tin Wi-Fi")
#define S_titlewifisettings localized(\
    "Settings saved", \
    "Đã lưu cài đặt")
#define S_titlewifi localized(\
    "Wi-Fi settings", \
    "Cài đặt Wi-Fi")
#define S_titleexit localized(\
    "Exit setup", \
    "Thoát thiết lập")
#define S_nonetworks localized(\
    "No Wi-Fi networks found. Scan again.", \
    "Chưa tìm thấy mạng Wi-Fi. Hãy quét lại.")
#define S_staticip localized(\
    "Static IP address", \
    "Địa chỉ IP tĩnh")
#define S_staticgw localized(\
    "Gateway", \
    "Cổng mạng")
#define S_staticdns localized(\
    "DNS server", \
    "Máy chủ DNS")
#define S_subnet localized(\
    "Subnet mask", \
    "Mặt nạ mạng")
#define S_exiting localized(\
    "Closing setup", \
    "Đang thoát thiết lập")
#define S_resetting localized(\
    "DeskBuddy will restart in a few seconds.", \
    "DeskBuddy sẽ khởi động lại sau vài giây.")
#define S_closing localized(\
    "You can close this page. Setup is still available.", \
    "Bạn có thể đóng trang này. Cổng thiết lập vẫn mở.")
#define HTTP_FORM_WIFI localized(\
    "<label for='s'>Network name (SSID)</label><input id='s' name='s' maxlength='32' autocorrect='off' autocapitalize='none' placeholder='{v}'><br/><label for='p'>Wi-Fi password</label><input id='p' name='p' maxlength='64' type='password' placeholder='{p}'><input type='checkbox' id='showpass' onclick='f()'> <label for='showpass'>Show password</label><br/>", \
    "<label for='s'>Tên mạng (SSID)</label><input id='s' name='s' maxlength='32' autocorrect='off' autocapitalize='none' placeholder='{v}'><br/><label for='p'>Mật khẩu Wi-Fi</label><input id='p' name='p' maxlength='64' type='password' placeholder='{p}'><input type='checkbox' id='showpass' onclick='f()'> <label for='showpass'>Hiện mật khẩu</label><br/>")
#define HTTP_SCAN_LINK localized(\
    "<br/><form action='/wifi?refresh=1' method='POST'><button name='refresh' value='1'>Scan again</button></form>", \
    "<br/><form action='/wifi?refresh=1' method='POST'><button name='refresh' value='1'>Quét lại</button></form>")
#define HTTP_FORM_END localized(\
    "<br/><br/><button type='submit'>Save</button></form>", \
    "<br/><br/><button type='submit'>Lưu</button></form>")
#define HTTP_SAVED localized(\
    "<div class='msg'>Trying to connect. If it fails, rejoin DeskBuddy-Setup and try again.</div>", \
    "<div class='msg'>Đang thử kết nối. Nếu chưa thành công, hãy kết nối lại mạng DeskBuddy-Setup rồi thử lại.</div>")
#define HTTP_STATUS_ON localized(\
    "<div class='msg S'>Connected to {v}. IP address: {i}.</div>", \
    "<div class='msg S'>Đã kết nối {v}. Địa chỉ IP: {i}.</div>")
#define HTTP_STATUS_OFF localized(\
    "<div class='msg {c}'>Not connected to {v}.{r}</div>", \
    "<div class='msg {c}'>Chưa kết nối với {v}.{r}</div>")
#define HTTP_STATUS_OFFPW localized(\
    "<br/>Wi-Fi sign-in failed. Check the password.", \
    "<br/>Đăng nhập Wi-Fi thất bại. Hãy kiểm tra mật khẩu.")
#define HTTP_STATUS_OFFNOAP localized(\
    "<br/>Wi-Fi network not found.", \
    "<br/>Không tìm thấy mạng Wi-Fi.")
#define HTTP_STATUS_OFFFAIL localized(\
    "<br/>Couldn't connect to Wi-Fi.", \
    "<br/>Chưa kết nối được Wi-Fi.")
#define HTTP_STATUS_NONE localized(\
    "<div class='msg'>No Wi-Fi network selected.</div>", \
    "<div class='msg'>Chưa chọn mạng Wi-Fi.</div>")
#define HTTP_BACKBTN localized(\
    "<hr><br/><form action='/' method='get'><button>Back</button></form>", \
    "<hr><br/><form action='/' method='get'><button>Quay lại</button></form>")
