#pragma once
#include "core.h"

namespace agenda {
struct CalendarCredentials {
    std::string client_id;
    std::string client_secret;
    std::string refresh_token;
    std::string calendar_id = "primary";
};

// Requires a synchronized clock and the caller's local TZ (Europe/Rome).
// Uses verified HTTPS only. On failure events is unchanged; errors never include
// credentials, server response bodies, URLs, event details or access tokens.
bool fetch_day(const CalendarCredentials& credentials, int day_YYYYMMDD,
               std::vector<Event>& events, std::string& error);
bool fetch_today(const CalendarCredentials& credentials,
                 std::vector<Event>& events, std::string& error);
}
