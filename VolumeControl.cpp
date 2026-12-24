#include "VolumeControl.h"

// Always compares with the clock of this moment. A time saved a little earlier in the
// same loop would be before `start`, and the difference a huge number.
static uint32_t since(uint32_t start) {
  return millis() - start;
}

// ---------------------------------------------------------------- the level

bool VolumeControl::known(int& level) const {
  const Azur851A::State& s = amp_.state();
  level = s.volume;
  return s.volumeFresh && s.volumeRamp == 0;
}

bool VolumeControl::currentLevel(int& level) const {
  if (!known(level)) return false;
  if (wantSet_) level = want_;
  else {
    if (inFlight_ && !elsewhere_) level = sent_;
    if (wantSteps_) level = constrain(level + wantSteps_, 0, limit_);
  }
  return true;
}

void VolumeControl::handleReport(int level) {
  levelMs_ = millis();
  if (!inFlight_) return;
  if (level == sent_) {
    inFlight_ = false;
    return;
  }
  // The amp may report the levels it passes on the way. Anything else is a change made
  // at the amp or with the IR remote.
  const bool onTheWay = from_ >= 0 && level >= (from_ < sent_ ? from_ : sent_) && level <= (from_ < sent_ ? sent_ : from_);
  if (onTheWay) return;
  elsewhere_ = true;
  wantSet_ = false;
}

// The remembered level may be louder than the real one, so don't build on it.
void VolumeControl::forget() {
  Azur851A::State& s = amp_.state();
  s.volume = Azur851A::UNKNOWN;
  s.volumeFresh = false;
}

// ---------------------------------------------------------------- finding it out

// Volume Stop, followed by a question that is always answered. Replies come in order,
// so if only the second one is answered, the first one got lost or the amp doesn't
// report its level this way.
bool VolumeControl::learn() {
  const Azur851A::State& s = amp_.state();
  if (!amp_.volumeStop()) return false;
  learn_ = LEARN_STOP;
  learnMs_ = millis();
  learnReports_ = s.volumeReports;
  learnPongs_ = s.pongs;
  pongMs_ = 0;
  relearn_ = false;
  amp_.ping();
  return true;
}

// Down, so that a lost Volume Stop can never make it louder.
bool VolumeControl::nudge() {
  if (!amp_.volumeDown()) return false;
  amp_.volumeStop();
  learn_ = LEARN_NUDGE;
  learnMs_ = millis();
  learnReports_ = amp_.state().volumeReports;
  return true;
}

void VolumeControl::learnLoop() {
  if (learn_ == LEARN_NO) {
    if (relearn_) learn();
    return;
  }
  const Azur851A::State& s = amp_.state();
  int level;

  // A reply to an earlier ping() may still come in: count only from the moment that
  // everything has been sent, and then give the reply to Volume Stop some extra time.
  if (learn_ == LEARN_STOP && pongMs_ == 0) {
    if (amp_.sending()) learnPongs_ = s.pongs;
    else if (s.pongs != learnPongs_) pongMs_ = millis() | 1;
  }

  if (s.volumeReports != learnReports_ && known(level) && (learn_ == LEARN_STOP || !amp_.sending())) {
    nudged_ = learn_ != LEARN_STOP;
    stopMissed_ = nudged_;  // if so, Volume Stop still gets one chance next time
    learn_ = LEARN_NO;
  } else if (learn_ == LEARN_STOP && pongMs_ && (int32_t)since(pongMs_) > (int32_t)STOP_REPLY_MS) {
    // No level. Not even the last one can be trusted now. If nobody is waiting for it
    // (any more), leave it at that.
    if (!wanted()) learn_ = LEARN_NO;
    else if (stopMissed_ ? nudge() : learn()) stopMissed_ = true;
  } else if (learn_ == LEARN_NUDGE && since(learnMs_) > 600) {
    learn_ = LEARN_NUDGE_STOP;
    amp_.volumeStop();
  } else if (since(learnMs_) > REPLY_MS) {  // no answer, give up
    learn_ = LEARN_NO;
    forget();
    drop();
    amp_.volumeStop();
  }
}

// ---------------------------------------------------------------- changing it

void VolumeControl::drop() {
  wantSet_ = false;
  wantSteps_ = 0;
  holdDirection_ = 0;
}

void VolumeControl::sent(int level, int before) {
  inFlight_ = true;
  elsewhere_ = false;
  nudged_ = false;
  from_ = before;
  sent_ = level;
  sentMs_ = millis();
}

// Works out the change that is waiting and sends it, both at the same instant.
void VolumeControl::changeLoop() {
  const bool holdStep = holdDirection_ && since(stepMs_) >= STEP_MS;
  if (learn_ != LEARN_NO || inFlight_ || !(wantSet_ || wantSteps_ || holdStep)) return;

  int level;
  if (!known(level) || since(levelMs_) > (stopMissed_ && !amp_.state().answersStop ? NUDGE_VERIFY_MS : VERIFY_MS)) {
    learn();
    return;
  }

  int next;
  if (wantSteps_) {
    next = level + wantSteps_ + (nudged_ && level > 0 ? 1 : 0);  // that was at least one step down
  } else if (wantSet_) {
    const bool same = level == was_ || (nudged_ && level < was_ && level >= was_ - 2);
    if (!same) {  // changed in the meantime
      wantSet_ = false;
      return;
    }
    next = want_;
  } else {
    next = level + holdDirection_;
  }

  next = constrain(next, 0, limit_);
  if (next != level) {
    if (!amp_.setVolumeNow(next)) return;  // work it out again in the next loop
    sent(next, level);
  }
  nudged_ = false;
  if (wantSteps_) wantSteps_ = 0;
  else if (wantSet_) wantSet_ = false;
  else {
    stepMs_ = millis();
    holdSteps_++;
  }
}

bool VolumeControl::set(int level) {
  // Doesn't depend on the current level, so it doesn't have to wait for anything.
  drop();
  if (learn_ == LEARN_NUDGE || learn_ == LEARN_NUDGE_STOP) amp_.volumeStop();
  learn_ = LEARN_NO;
  level = constrain(level, 0, limit_);
  int before;
  if (!known(before)) before = -1;
  if (!amp_.setVolume(level)) return false;
  sent(level, before);
  return true;
}

void VolumeControl::setFrom(int was, int level) {
  holdDirection_ = 0;
  if (!wantSet_) {  // otherwise it only moves the level that is already waiting
    wantSet_ = true;
    was_ = was;
  }
  want_ = constrain(level, 0, limit_);
  wantMs_ = millis();
}

void VolumeControl::step(int direction) {
  direction = constrain(direction, -1, 1);
  if (direction == 0) return;
  wantMs_ = millis();
  if (wantSet_) want_ = constrain(want_ + direction, 0, limit_);
  else wantSteps_ = constrain(wantSteps_ + direction, -3, 3);
}

void VolumeControl::holdStart(int direction, int id) {
  holdDirection_ = direction > 0 ? 1 : -1;
  holdId_ = id;
  holdSteps_ = 0;
  keepAliveMs_ = millis();
  stepMs_ = millis() - STEP_MS;
}

void VolumeControl::holdKeepAlive(int id) {
  expire();  // it may be too late
  if (holdDirection_ && id == holdId_) keepAliveMs_ = millis();
}

void VolumeControl::holdEnd(int id) {
  if (id == 0 || id == holdId_) holdDirection_ = 0;
}

void VolumeControl::expire() {
  if (since(keepAliveMs_) > KEEPALIVE_MS || (holdDirection_ > 0 && holdSteps_ >= MAX_HOLD_UP_STEPS)) holdDirection_ = 0;
  if (since(wantMs_) > WANT_MS) {
    wantSet_ = false;
    wantSteps_ = 0;
  }
}

// Turned above the limit from the front panel or IR remote: stop it, and if it is still
// above the limit at the moment of sending, pull it back down.
void VolumeControl::limitLoop() {
  const Azur851A::State& s = amp_.state();
  if (inFlight_) return;  // a lower level is already on its way
  if (!s.volumeFresh || s.volume <= limit_) {
    limitStopped_ = false;
    return;
  }
  drop();
  if (since(limitMs_) < 1000) return;
  if (!limitStopped_) {
    limitStopped_ = amp_.volumeStopNow();
  } else if (amp_.setVolumeNow(limit_)) {
    sent(limit_, s.volume);
    limitStopped_ = false;
    limitMs_ = millis();
    learn_ = LEARN_NO;
  }
}

void VolumeControl::loop() {
  const Azur851A::State& s = amp_.state();

  if (s.volumeReports - seenReports_ > 16) seenReports_ = s.volumeReports - 16;
  while (seenReports_ != s.volumeReports) {
    seenReports_++;
    handleReport(s.recentLevels[seenReports_ % 16]);
  }

  // The amp stopped answering: whatever was going on is over.
  if (s.noReply && !wasLost_) {
    drop();
    inFlight_ = relearn_ = false;
    learn_ = LEARN_NO;
  }
  wasLost_ = s.noReply;

  if (inFlight_ && since(sentMs_) > REPLY_MS) {
    inFlight_ = false;
    // Not confirmed. That is normal for the level the amp was already at. Otherwise
    // find out what the level is now.
    if (elsewhere_ || s.volume != sent_) {
      holdDirection_ = 0;
      forget();
      relearn_ = true;
    }
  }

  expire();  // before anything that would act on it
  learnLoop();
  limitLoop();
  changeLoop();
}

const char* VolumeControl::sendRaw(String line) {
  line.trim();
  if (line.length() == 0) return "Empty command.";
  if (line[0] != '#') line = "#" + line;
  if (line.length() > 22) return "Command too long.";
  for (size_t i = 0; i < line.length(); i++) {
    // Also stops a second command being hidden behind a line break.
    if (line[i] < 0x20 || line[i] > 0x7E || (i > 0 && line[i] == '#')) return "Only one command of plain characters.";
  }
  const char* c = line.c_str();
  if (line.length() < 6 || !isdigit((unsigned char)c[1]) || c[2] != ',' ||
      !isdigit((unsigned char)c[3]) || !isdigit((unsigned char)c[4]) || c[5] != ',')
    return "Format: #1,13,20 (group, two-digit number, data).";

  if (c[1] == '1') {
    const int number = (c[3] - '0') * 10 + (c[4] - '0');
    if (number == 14) return "Volume Up (#1,14) is blocked: it keeps rising until stopped. Use #1,13,NN.";
    if (number == 13) {
      const char* d = c + 6;
      const size_t n = strlen(d);
      if (n < 1 || n > 2 || !isdigit((unsigned char)d[0]) || (n == 2 && !isdigit((unsigned char)d[1])))
        return "Volume must be 00 to 96.";
      if (atoi(d) > 96) return "Volume must be 00 to 96.";
      return set(atoi(d)) ? nullptr : "Too many commands waiting, try again.";
    }
  }
  return amp_.sendRaw(line) ? nullptr : "Too many commands waiting, try again.";
}
