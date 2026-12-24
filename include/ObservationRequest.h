// Copyright (C) David Brodrick, CSIRO Australia Telescope National Facility
// Distributed under the GNU General Public License, version 2.

#ifndef SAC_OBSERVATION_REQUEST_H
#define SAC_OBSERVATION_REQUEST_H

#include <TimeCoord.h>
#include <string>
#include <vector>

// sacmon and sacmkwav merge consecutive -F and -T arguments. Keep each
// argument intact, including spaces in file names. Each tool interprets
// a zero start or end time according to its own default time window.
struct ObservationSource {
    std::string filename;
    timegen_t start = 0;
    timegen_t end = 0;
};

using ObservationRequest = std::vector<ObservationSource>;

inline bool parseObservationTime(const std::string &value, timegen_t &result) {
    if (value == "0") {
        result = 0;
        return true;
    }
    struct tm local = {};
    local.tm_isdst = -1;
    const char *end = strptime(value.c_str(), "%Y.%m.%d.%H:%M:%S", &local);
    if (!end || *end) return false;
    const int day = local.tm_mday;
    time_t seconds = mktime(&local);
    if (seconds == -1 || local.tm_mday != day) return false;
    result = static_cast<timegen_t>(seconds) * 1000000;
    return true;
}

// On success leave i at the last argument consumed by this request.
inline bool parseObservationRequest(int argc, char *argv[], int &i, ObservationRequest &request) {
    while (i < argc) {
        std::string option = argv[i];
        ObservationSource source;
        if (option == "-F") {
            if (++i >= argc || !*argv[i]) return false;
            source.filename = argv[i];
        } else if (option == "-T") {
            if (i+2 >= argc || !parseObservationTime(argv[i+1], source.start) ||
                !parseObservationTime(argv[i+2], source.end)) return false;
            i += 2;
        } else break;
        request.push_back(source);
        ++i;
    }
    --i;
    return !request.empty();
}

#endif
