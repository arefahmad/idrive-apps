// SPDX-License-Identifier: GPL-3.0-or-later
#include "guidance_hook.h"

#include <cstring>

#include "route_box.h"

namespace woc {

namespace {

/* At most this many CarPlay manoeuvres kept by index, and in a list. */
const size_t kMaxManeuvers = 256, kMaxList = 64;

struct Reader {
    const uint8_t *p;
    size_t n, at;
    bool bad;

    bool take(size_t k) { if (bad || k > n - at) { bad = true; return false; } return true; }
    uint8_t u8() { if (!take(1)) return 0; return p[at++]; }
    uint16_t u16() { if (!take(2)) return 0; uint16_t v = (uint16_t)(p[at] | p[at + 1] << 8); at += 2; return v; }
    uint32_t u32()
    {
        if (!take(4))
            return 0;
        uint32_t v = (uint32_t)p[at] | (uint32_t)p[at + 1] << 8 | (uint32_t)p[at + 2] << 16 | (uint32_t)p[at + 3] << 24;
        at += 4;
        return v;
    }
    std::string str()
    {
        const uint16_t k = u16();
        if (k > 255 || !take(k))
            return bad = true, std::string();
        std::string s(reinterpret_cast<const char *>(p + at), k);
        at += k;
        return s;
    }
};

uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]; }

bool blank(const std::string &s) { return s.find_first_not_of(' ') == std::string::npos; }

/* iAP2 ManeuverType */
enum {
    kNoTurn = 0, kLeft = 1, kRight = 2, kStraight = 3, kUTurn = 4, kFollowRoad = 5, kEnterRoundabout = 6,
    kExitRoundabout = 7, kOffRamp = 8, kOnRamp = 9, kArriveEndOfNavigation = 10, kStartRoute = 11,
    kArrive = 12, kKeepLeft = 13, kKeepRight = 14, kEnterFerry = 15, kExitFerry = 16, kChangeFerry = 17,
    kStartRouteWithUTurn = 18, kUTurnAtRoundabout = 19, kLeftAtEnd = 20, kRightAtEnd = 21, kOffRampLeft = 22,
    kOffRampRight = 23, kArriveLeft = 24, kArriveRight = 25, kUTurnWhenPossible = 26, kArriveEndOfDirections = 27,
    kRoundaboutExit1 = 28, kRoundaboutExit19 = 46, kSharpLeft = 47, kSharpRight = 48, kSlightLeft = 49,
    kSlightRight = 50, kChangeHighway = 51, kChangeHighwayLeft = 52, kChangeHighwayRight = 53,
};

const uint16_t kHasType = 1, kHasRoad = 2, kHasDescription = 4, kHasDistanceText = 16, kHasUnits = 32, kHasSide = 64,
               kHasExitAngle = 256;
const uint16_t kUpdateState = 1, kUpdateDistanceText = 8, kUpdateUnits = 16, kUpdateList = 128;

}  // namespace

bool decode_hook(const uint8_t *p, size_t n, int *kind, CarPlayUpdate *u, CarPlayManeuver *m, SomeipCall *c)
{
    *kind = 0;
    if (!p || n < 8 || std::memcmp(p, "WOCG", 4) != 0 || p[4] != 1 || p[6] || p[7])
        return false;
    Reader r{p, n, 8, false};
    const int k = p[5];
    if (k == kHookCarPlayUpdate) {
        CarPlayUpdate v;
        v.fields = r.u16();
        v.state = r.u8();
        v.maneuver_state = r.u8();
        v.distance = r.u32();
        v.units = r.u8();
        v.count = r.u16();
        v.distance_text = r.str();
        v.road = r.str();
        const uint16_t len = r.u16();
        if (len > kMaxList)
            return false;
        for (uint16_t i = 0; i < len && !r.bad; i++)
            v.list.push_back(r.u16());
        if (r.bad || r.at != n)
            return false;
        *u = v;
    } else if (k == kHookCarPlayManeuver) {
        CarPlayManeuver v;
        v.fields = r.u16();
        v.index = r.u16();
        v.type = r.u8();
        v.side = r.u8();
        v.junction = r.u8();
        v.exit_angle = (int16_t)r.u16();
        v.distance = r.u32();
        v.units = r.u8();
        v.distance_text = r.str();
        v.road = r.str();
        v.description = r.str();
        const uint8_t len = r.u8();
        if (len > 16)
            return false;
        for (uint8_t i = 0; i < len && !r.bad; i++)
            v.angles.push_back((int16_t)r.u16());
        if (r.bad || r.at != n)
            return false;
        *m = v;
    } else if (k == kHookSomeip) {
        SomeipCall v;
        v.method = r.u16();
        v.version = r.u8();
        r.u8();
        const uint32_t len = r.u32();
        if (r.bad || len != n - r.at)
            return false;
        v.payload.assign(p + r.at, p + n);
        *c = v;
    } else {
        return false;
    }
    *kind = k;
    return true;
}

std::string carplay_distance(const std::string &text, uint8_t units)
{
    if (blank(text))
        return std::string();
    static const char *const names[] = {"km", "mi", "m", "yd", "ft"};
    return units < 5 ? road_text(text) + " " + names[units] : road_text(text);
}

std::string exit_number(const std::string &t)
{
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto letter = [&](char c) { return low(c) >= 'a' && low(c) <= 'z'; };
    for (size_t i = 0; i + 4 < t.size(); i++) {
        if (low(t[i]) != 'e' || low(t[i + 1]) != 'x' || low(t[i + 2]) != 'i' || low(t[i + 3]) != 't' || (i && letter(t[i - 1])))
            continue;
        size_t p = i + 4, from;
        while (p < t.size() && t[p] == ' ')
            p++;
        if (p == i + 4)
            continue;
        from = p;
        while (p < t.size() && digit(t[p]))
            p++;
        if (p == from || p - from > 4)
            continue;
        std::string n = t.substr(from, p - from);
        /* "42A", "42 A", "42A-B" */
        const bool apart = p + 1 < t.size() && t[p] == ' ';
        const size_t q = p + (apart ? 1 : 0);
        /* (a letter apart from it is a street's own, "7 A Street", before another name) */
        if (q < t.size() && t[q] >= 'A' && t[q] <= 'Z' && (q + 1 == t.size() || !letter(t[q + 1])) &&
            !(apart && q + 2 < t.size() && t[q + 2] >= 'A' && t[q + 2] <= 'Z')) {
            n += t[q];
            p = q + 1;
            if (p + 1 < t.size() && (t[p] == '-' || t[p] == '/') && t[p + 1] >= 'A' && t[p + 1] <= 'Z' &&
                (p + 2 == t.size() || !letter(t[p + 2]))) {
                n += t.substr(p, 2);
                p += 2;
            }
        }
        if (p < t.size() && (letter(t[p]) || digit(t[p])))
            continue;   /* "2nd" */
        return n;
    }
    return std::string();
}

Maneuver carplay_maneuver(const CarPlayManeuver &c)
{
    Maneuver m;
    const bool left_traffic = (c.fields & kHasSide) && c.side == 1;
    switch (c.type) {
    case kNoTurn:
    case kStraight:
    case kFollowRoad:
    case kEnterRoundabout:
    case kExitRoundabout:
    case kStartRoute: m.kind = Maneuver::Straight; break;
    case kLeft:
    case kLeftAtEnd: m.kind = Maneuver::Left; break;
    case kRight:
    case kRightAtEnd: m.kind = Maneuver::Right; break;
    case kSharpLeft: m.kind = Maneuver::SharpLeft; break;
    case kSharpRight: m.kind = Maneuver::SharpRight; break;
    case kSlightLeft: m.kind = Maneuver::SlightLeft; break;
    case kSlightRight: m.kind = Maneuver::SlightRight; break;
    case kUTurn:
    case kStartRouteWithUTurn:
    case kUTurnWhenPossible: m.kind = left_traffic ? Maneuver::UTurnRight : Maneuver::UTurn; break;
    case kKeepLeft:
    case kChangeHighwayLeft: m.kind = Maneuver::KeepLeft; break;
    case kKeepRight:
    case kChangeHighwayRight: m.kind = Maneuver::KeepRight; break;
    case kOffRampLeft: m.kind = Maneuver::ExitLeft; break;
    case kOffRampRight: m.kind = Maneuver::ExitRight; break;
    case kOffRamp: m.kind = left_traffic ? Maneuver::ExitLeft : Maneuver::ExitRight; break;
    case kArriveEndOfNavigation:
    case kArrive:
    case kArriveEndOfDirections: m.kind = Maneuver::Arrive; break;
    case kArriveLeft: m.kind = Maneuver::ArriveLeft; break;
    case kArriveRight: m.kind = Maneuver::ArriveRight; break;
    default:
        if (c.type == kUTurnAtRoundabout || (c.type >= kRoundaboutExit1 && c.type <= kRoundaboutExit19)) {
            /* drawn anticlockwise: where traffic keeps right only */
            if (left_traffic) {
                m.kind = Maneuver::Other;
            } else if (c.fields & kHasExitAngle) {
                int a = c.exit_angle % 360;
                a = a > 180 ? a - 360 : a <= -180 ? a + 360 : a;
                m.kind = Maneuver::Roundabout;
                m.exit_deg = a;
            } else if (c.type == kUTurnAtRoundabout) {
                m.kind = Maneuver::Roundabout;
                m.exit_deg = 180;
            } else {
                m.kind = Maneuver::Other;
            }
        } else {
            m.kind = Maneuver::Other;   /* on and off ferries, motorway entries, a change of motorway */
        }
    }
    if (!(c.fields & kHasType))
        m.kind = Maneuver::Other;
    const std::string road = (c.fields & kHasRoad) && !blank(c.road) ? c.road : (c.fields & kHasDescription) ? c.description : "";
    m.road = road_text(road);
    if (c.fields & kHasDescription) {
        m.text = road_text(c.description);
        m.exit = exit_number(c.description);
    }
    if (m.exit.empty() && (c.fields & kHasRoad))
        m.exit = exit_number(c.road);
    if (c.fields & kHasDistanceText)
        m.distance = carplay_distance(c.distance_text, (c.fields & kHasUnits) ? c.units : 0xFF);
    return m;
}

bool PhoneGuidance::on_datagram(const uint8_t *p, size_t n, int pid)
{
    int kind = 0;
    CarPlayUpdate u;
    CarPlayManeuver m;
    SomeipCall c;
    if (!decode_hook(p, n, &kind, &u, &m, &c))
        return false;
    if (kind == kHookCarPlayUpdate || kind == kHookCarPlayManeuver) {
        State &s = src_[CarPlay];
        if (s.pid != pid) {   /* another carplay: nothing of the last one's */
            maneuvers_.clear();
            raw_.clear();
            update_ = CarPlayUpdate();
            revision_++;
        }
        s.pid = pid;
        if (kind == kHookCarPlayUpdate) {
            if (((u.fields & kUpdateState) && u.state != update_.state) || ((u.fields & kUpdateList) && u.list != update_.list) ||
                ((u.fields & kUpdateUnits) && u.units != update_.units))
                revision_++;
            /* fields an update leaves out keep their last value */
            if (u.fields & kUpdateState)
                update_.state = u.state;
            if (u.fields & kUpdateDistanceText)
                update_.distance_text = u.distance_text;
            if (u.fields & kUpdateUnits)
                update_.units = u.units;
            if (u.fields & kUpdateList)
                update_.list = u.list;
            update_.fields |= u.fields;
            if (update_.state == 0 || update_.state == 2) {   /* no route, or arrived */
                maneuvers_.clear();
                raw_.clear();
            }
        } else if (maneuvers_.size() < kMaxManeuvers || maneuvers_.count(m.index)) {
            maneuvers_[m.index] = m;
            raw_[m.index].assign(p, p + n);
            revision_++;
        }
        s.guiding = (update_.fields & kUpdateState) && update_.state != 0 && update_.state != 2;
        rebuild_carplay();
        return true;
    }
    State &s = src_[AndroidAuto];
    if (s.pid != pid)
        s = State();
    s.pid = pid;
    if (c.method == 9) {   /* setGuidanceState: u32 the state (0 inactive), u32 the provider */
        if (c.payload.size() >= 4 && be32(c.payload.data()) == 0) {
            s.guiding = false;
            s.list.clear();
        }
    } else if (c.method == 11 || c.method == 13) {
        std::vector<RouteBoxEvent> events;
        if (parse_event_list(c.payload.data(), c.payload.size(), &events)) {
            s.list.clear();
            for (const RouteBoxEvent &e : events) {
                const Maneuver x = event_maneuver(e);
                if (x.kind != Maneuver::None)
                    s.list.push_back(x);
            }
            s.guiding = true;
        }
    }
    return true;
}

std::vector<uint8_t> PhoneGuidance::keep() const
{
    std::vector<uint8_t> out;
    if (!active(CarPlay))
        return out;
    const auto u16 = [](std::vector<uint8_t> *b, unsigned v) {
        b->push_back((uint8_t)v);
        b->push_back((uint8_t)(v >> 8));
    };
    for (const auto &r : raw_) {
        u16(&out, (unsigned)r.second.size());
        out.insert(out.end(), r.second.begin(), r.second.end());
    }
    std::vector<uint8_t> d = {'W', 'O', 'C', 'G', 1, (uint8_t)kHookCarPlayUpdate, 0, 0};
    u16(&d, update_.fields & (kUpdateState | kUpdateUnits | kUpdateList));
    d.push_back(update_.state);
    d.push_back(0);
    d.insert(d.end(), 4, 0);   /* the distance */
    d.push_back(update_.units);
    u16(&d, (unsigned)update_.list.size());
    u16(&d, 0);                /* its text, and the road */
    u16(&d, 0);
    u16(&d, (unsigned)update_.list.size());
    for (const uint16_t i : update_.list)
        u16(&d, i);
    u16(&out, (unsigned)d.size());
    out.insert(out.end(), d.begin(), d.end());
    return out;
}

bool PhoneGuidance::restore(const uint8_t *p, size_t n, int pid)
{
    size_t at = 0;
    bool good = p && n > 0 && pid > 0;
    while (good && at < n) {
        const size_t len = n - at >= 2 ? (size_t)(p[at] | p[at + 1] << 8) : 0;
        good = len > 0 && len <= n - at - 2 && p[at + 2 + (len > 5 ? 5 : 0)] != kHookSomeip && on_datagram(p + at + 2, len, pid);
        at += 2 + len;
    }
    if (!good || !active(CarPlay)) {
        gone(CarPlay);
        return false;
    }
    return true;
}

void PhoneGuidance::rebuild_carplay()
{
    State &s = src_[CarPlay];
    s.list.clear();
    if (!s.guiding)
        return;
    for (size_t i = 0; i < update_.list.size(); i++) {
        const auto it = maneuvers_.find(update_.list[i]);
        if (it == maneuvers_.end())
            break;   /* not described yet: the list ends before it */
        Maneuver m = carplay_maneuver(it->second);
        if (i == 0)
            m.distance = (update_.fields & kUpdateDistanceText)
                             ? carplay_distance(update_.distance_text, (update_.fields & kUpdateUnits) ? update_.units : 0xFF)
                             : std::string();
        s.list.push_back(m);
    }
}

int PhoneGuidance::pick(int provider) const
{
    if (provider == 1)
        return active(CarPlay) ? CarPlay : -1;
    if (provider == 2)
        return active(AndroidAuto) ? AndroidAuto : -1;
    return -1;
}

}  // namespace woc
