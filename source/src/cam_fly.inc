// LinkoArts (fork): the editor's camera goes to the next framing instead of cutting to it. Plain numbers, no game: tests/cam_fly.cpp.
// A frame of the view: the point it circles (x, y, z), its turn and pitch in degrees, how far it stands.
struct CamAt {
    float v[6] = {};
};
struct CamFly {
    static constexpr double LONG = 0.6;  // seconds
    CamAt from, last;
    float speed[6] = {}, off[6] = {};  // a second, on the way: how fast it goes, and how fast it left
    double t0 = -1;     // when it left; below nought: it stands
    bool have = false;  // `last` was on the screen
    bool asked = false;
    double seen = 0;    // when `last` was
    void stop() { *this = CamFly{}; }
    // The frame for this moment, `to` being where the view belongs. The player may turn it on the way: `to` moves, and it still ends there.
    CamAt go(const CamAt& to, double now)
    {
        if (asked && have) {
            from = last, t0 = now;
            std::copy(speed, speed + 6, off);  // turned to another place on the way: it does not stop first
        }
        asked = false;
        float far2 = 0;
        for (int i = 0; i < 3; ++i) far2 += (to.v[i] - from.v[i]) * (to.v[i] - from.v[i]);
        CamAt at = to;
        const double x = t0 < 0 ? 1. : (now - t0) / LONG;
        if (x >= 1. || x < 0. || far2 > 9.f || from.v[5] <= 0 || to.v[5] <= 0)  // another place: nothing to fly over
            t0 = -1;
        else {
            const float e = static_cast<float>(x * x * (3. - 2. * x)), run = static_cast<float>(x * (1. - x) * (1. - x) * LONG);
            // How far it stands goes as the eye sees it: twice as near takes as long everywhere.
            const float far_ = std::log(to.v[5] / from.v[5]);
            for (int i = 0; i < 5; ++i) at.v[i] = from.v[i] + (i == 3 ? std::remainder(to.v[i] - from.v[i], 360.f) : to.v[i] - from.v[i]) * e + off[i] * run;
            at.v[5] = from.v[5] * std::exp(far_ * e + off[5] * run);
        }
        const float dt = static_cast<float>(now - seen);
        if (t0 < 0) std::fill(speed, speed + 6, 0.f);  // (it stands, or goes with the player's hand)
        else if (dt > 0) {
            for (int i = 0; i < 5; ++i) speed[i] = (i == 3 ? std::remainder(at.v[i] - last.v[i], 360.f) : at.v[i] - last.v[i]) / dt;
            speed[5] = std::log(at.v[5] / last.v[5]) / dt;
        }
        seen = now;
        last = at, have = true;
        return at;
    }
};
