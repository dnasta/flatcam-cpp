#include "gui/sim/SimPlayer.h"

#include <QElapsedTimer>
#include <algorithm>
#include <memory>

namespace flatcam::gui {

SimPlayer::SimPlayer(Clock clock, QObject* parent) : QObject(parent), clock_(std::move(clock)) {
    if (!clock_) {
        auto timer = std::make_shared<QElapsedTimer>();
        timer->start();
        clock_ = [timer] { return static_cast<double>(timer->nsecsElapsed()) * 1e-9; };
    }
    timer_.setInterval(16);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
}

double SimPlayer::now() const { return clock_(); }

void SimPlayer::setSimulation(const GcodeSimulation* sim) {
    sim_ = sim;
    time_ = 0.0;
    setPlaying(false);
    Q_EMIT timeChanged(time_);
}

void SimPlayer::setPlaying(bool on) {
    if (on == playing_) return;
    playing_ = on;
    if (on) {
        lastNow_ = now();
        timer_.start();
    } else {
        timer_.stop();
    }
    Q_EMIT playingChanged(playing_);
}

void SimPlayer::tick() {
    if (!playing_) return;
    const double n = now();
    const double dt = std::max(0.0, n - lastNow_);
    lastNow_ = n;
    const double tot = total();
    time_ = std::min(tot, time_ + dt * speed_);
    Q_EMIT timeChanged(time_);
    if (time_ >= tot) setPlaying(false);
}

void SimPlayer::play() {
    if (!sim_ || sim_->empty()) return;
    if (time_ >= total()) {
        time_ = 0.0;
        Q_EMIT timeChanged(time_);
    }
    setPlaying(true);
}

void SimPlayer::pause() { setPlaying(false); }

void SimPlayer::toggle() {
    if (playing_) pause();
    else play();
}

void SimPlayer::stop() {
    setPlaying(false);
    time_ = 0.0;
    Q_EMIT timeChanged(time_);
}

void SimPlayer::seek(double t) {
    time_ = std::clamp(t, 0.0, total());
    if (playing_) lastNow_ = now();
    Q_EMIT timeChanged(time_);
}

void SimPlayer::toEnd() {
    setPlaying(false);
    time_ = total();
    Q_EMIT timeChanged(time_);
}

void SimPlayer::stepForward() {
    if (!sim_ || sim_->empty()) return;
    const int cur = sim_->stateAt(time_).line;
    for (int l = cur + 1; l <= sim_->lineCount(); ++l) {
        const double t = sim_->timeOfLine(l);
        if (t > time_ + 1e-12) {
            seek(t);
            return;
        }
        if (t >= total()) break;
    }
    seek(total());
}

void SimPlayer::stepBack() {
    if (!sim_ || sim_->empty()) return;
    int cur = sim_->stateAt(time_).line;
    // Si ya pasó el comienzo de la línea actual, vuelve a ese comienzo; si no, a la anterior.
    const double here = sim_->timeOfLine(cur);
    if (here < time_ - 1e-9) {
        seek(here);
        return;
    }
    for (int l = cur - 1; l >= 1; --l) {
        const double t = sim_->timeOfLine(l);
        if (t < time_ - 1e-12) {
            seek(t);
            return;
        }
    }
    seek(0.0);
}

void SimPlayer::setSpeed(double factor) {
    if (!(factor > 0.0)) return;
    speed_ = std::clamp(factor, 0.01, 10000.0);
    Q_EMIT speedChanged(speed_);
}

}  // namespace flatcam::gui
