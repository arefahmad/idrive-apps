// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Robert Nisipeanu
#include "phone_card_setting.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>

#include "log.h"

namespace woc {

const char *const PhoneCardSetting::kFile = "phone_card";

namespace {

const char kKey[] = "phone_card";

/* text as the file at path, whole or not at all (mode 0644: carplay reads it). */
bool write_whole(const std::string &path, const std::string &text)
{
    const std::string tmp = path + ".tmp";
    const int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    const bool whole = fd >= 0 && write(fd, text.data(), text.size()) == (ssize_t)text.size() && fsync(fd) == 0;
    if (fd >= 0)
        close(fd);
    if (whole && fchmodat(AT_FDCWD, tmp.c_str(), 0644, 0) == 0 && rename(tmp.c_str(), path.c_str()) == 0)
        return true;
    unlink(tmp.c_str());
    return false;
}

}  // namespace

const char *PhoneCardSetting::name_of(Place p)
{
    return p == Middle ? "middle" : p == Left ? "left" : p == LeftSmall ? "left_small" : p == TopHalf ? "top_half" : "top";
}

bool PhoneCardSetting::known(const std::string &value, Place *out)
{
    for (Place p : {Middle, Left, LeftSmall, TopHalf, Top})
        if (value == name_of(p)) {
            *out = p;
            return true;
        }
    return false;
}

PhoneCardSetting::Safe PhoneCardSetting::safe_of(Place p)
{
    /* at the top: 65 px further up, the bottom edge (the arrow's) where it was */
    if (p == TopHalf || p == Top)
        return p == TopHalf ? Safe{252, 433, 418, 7} : Safe{504, 433, 286, 7};
    /* y 72 and the height 368 as ever: the card 30 px below the top, the
     * position arrow at the bottom, 38 px inside the visible outline */
    return p == Middle ? Safe{504, 368, 286, 72} : p == Left ? Safe{504, 368, 168, 72} : Safe{360, 368, 168, 72};
}

std::string PhoneCardSetting::file_text(Place p)
{
    const Safe s = safe_of(p);
    return std::string("wocphonecard 1\nplace ") + name_of(p) + "\nsafe " + std::to_string(s.w) + " " + std::to_string(s.h) + " " +
           std::to_string(s.x) + " " + std::to_string(s.y) + "\nend\n";
}

PhoneCardSetting::PhoneCardSetting(const std::string &conf, const std::string &state_path) : path_(state_path)
{
    if (!known(conf, &place_)) {
        log_warn("settings: %s must be top_half, top, middle, left or left_small, not \"%s\": top_half", kKey, conf.c_str());
        place_ = TopHalf;
    }
    if (access(path_.c_str(), F_OK) != 0)
        return;
    std::ifstream f(path_);
    std::string line;
    const std::string prefix = std::string(kKey) + " = ";
    while (f && std::getline(f, line))
        if (line.compare(0, prefix.size(), prefix) == 0) {
            const std::string value = line.substr(prefix.size());
            if (!known(value, &place_))
                log_warn("%s: %s must be top_half, top, middle, left or left_small, not \"%s\": the configuration's", path_.c_str(), kKey,
                         value.c_str());
        }
}

bool PhoneCardSetting::set(const std::string &value)
{
    if (!known(value, &place_))
        return false;
    if (!write_whole(path_, std::string(kKey) + " = " + name() + "\n"))
        log_warn("phone card: cannot write %s; the place (%s) lasts until the service stops", path_.c_str(), name());
    return true;
}

bool PhoneCardSetting::publish(const std::string &dir, int64_t now_ms)
{
    const std::string path = dir + "/" + kFile, text = file_text(place_);
    if (text == written_ && (checked_ms_ < 0 || now_ms - checked_ms_ < 10000 || access(path.c_str(), F_OK) == 0)) {
        if (now_ms - checked_ms_ >= 10000)
            checked_ms_ = now_ms;
        return false;
    }
    checked_ms_ = now_ms;
    if (!write_whole(path, text)) {
        if (!failed_said_)
            log_warn("phone card: cannot write %s: carplay's card keeps its place until it can be", path.c_str());
        failed_said_ = true;
        written_.clear();
        return false;
    }
    failed_said_ = false;
    written_ = text;
    log_info("phone card: %s, safe area %ux%u at %u,%u in %s", name(), safe().w, safe().h, safe().x, safe().y, path.c_str());
    return true;
}

}  // namespace woc
