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
  // Finding out the level by turning it down makes it unknown for a moment. A drag that is
  // waiting for just that goes on.
  if (!known(level) && !(wantSet_ && learn_ == LEARN_NUDGE)) return false;
  if (wantSet_) level = want_;
  else {
    if (inFlight_ && !elsewhere_) level = sent_;
    if (wantSteps_) level = constrain(level + wantSteps_, 0, limit_);
  }
  return true;
}

void VolumeControl::handleReport(int level) {
  nudgesMissed_ = 0;
  reportMs_ = millis();
  rising_ = level > lastLevel_;
  lastLevel_ = level;
  if (!inFlight_) return;
  if (level == sent_) {
    inFlight_ = false;
    return;
  }
  // The amp may report the levels it passes on the way: then give it time to get there.
  // Anything else is a change made at the amp or with the IR remote.
  const bool onTheWay = from_ < 0 || (level >= (from_ < sent_ ? from_ : sent_) && level <= (from_ < sent_ ? sent_ : from_));
  if (onTheWay) {
    if (level != from_) sentMs_ = millis();
    from_ = level;
    return;
  }
  elsewhere_ = true;
  if (wantSet_) {
    wantSet_ = false;
    failed();
  }
}

// How long the amp may take to go from this level to the one that was sent. Asking for the
// level too early would stop it half way, because that is done with a Volume Stop.
uint32_t VolumeControl::replyTime(int from) const {
  if (elsewhere_) return REPLY_MS;  // it won't get there any more
  const int steps = from < 0 ? (sent_ > 48 ? sent_ : 96 - sent_) : abs(sent_ - from);
  return REPLY_MS + steps * REPLY_STEP_MS;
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
  learnIdleStops_ = s.idleStops;
  learnPongs_ = s.pongs;
  pongMs_ = 0;
  relearn_ = false;
  amp_.ping();
  return true;
}

// Down, so that a lost Volume Stop can never make it louder. Doesn't wait in the queue,
// so it can't happen after the button was released.
bool VolumeControl::nudge() {
  if (!amp_.nudgeDownNow()) return false;
  learn_ = LEARN_NUDGE;
  learnMs_ = millis();
  learnStops_ = amp_.state().stopReports;
  if (!known(nudgedFrom_)) nudgedFrom_ = -1;
  stoppedAgain_ = false;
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
  // this one has been sent, and then give the reply to Volume Stop some extra time.
  if (learn_ == LEARN_STOP && pongMs_ == 0) {
    if (amp_.pinging()) learnPongs_ = s.pongs;
    else if (s.pongs != learnPongs_) pongMs_ = millis() | 1;
  }

  if (known(level) && (learn_ == LEARN_STOP ? s.volumeReports != learnReports_ : s.stopReports != learnStops_)) {
    // If it had to be turned down because Volume Stop wasn't answered, stopMissed_ stays set.
    // (The limiter also turns it down, but didn't ask first: that says nothing.)
    if (learn_ == LEARN_STOP) {
      stopMissed_ = false;
      if (s.idleStops != learnIdleStops_) answersStop_ = true;
    }
    learn_ = LEARN_NO;
  } else if (learn_ == LEARN_STOP && pongMs_ && (int32_t)since(pongMs_) > (int32_t)STOP_REPLY_MS) {
    // No level. Not even the last one can be trusted now. If nobody is waiting for it
    // (any more), leave it at that.
    if (!wanted()) learn_ = LEARN_NO;
    else if (stopMissed_ ? nudge() : learn()) stopMissed_ = true;
  } else if (learn_ == LEARN_NUDGE && !stoppedAgain_ && since(learnMs_) > STOP_REPLY_MS) {
    stoppedAgain_ = amp_.volumeStopNow();
  } else if (since(learnMs_) > REPLY_MS) {  // no answer, give up
    // An amp that is at 0 can't go down, and may not say anything then. Going to 1 gets it
    // out of there. If it wasn't at 0 after all, that only makes it quieter. One that has
    // answered Volume Stop before is probably just not listening now, unless it was at 0 before.
    const bool atZero = learn_ == LEARN_NUDGE &&
                        (++nudgesMissed_ >= 2 ? !answersStop_ || lastLevel_ == 0 : !answersStop_ && nudgedFrom_ == 0);
    const bool up = wantSteps_ > 0 || holdDirection_ > 0;
    learn_ = LEARN_NO;
    forget();
    drop();
    failed();
    if (atZero && up && set(1)) from_ = 1;  // don't wait long for the answer
    else amp_.volumeStop();
  }
}

// ---------------------------------------------------------------- changing it

void VolumeControl::drop() {
  wantSet_ = false;
  wantSteps_ = 0;
  holdDirection_ = 0;
}

// The change that was asked for didn't happen.
void VolumeControl::failed() {
  unmute_ = false;
}

void VolumeControl::sent(int level, int before) {
  inFlight_ = true;
  elsewhere_ = false;
  nudgedFrom_ = -1;
  from_ = before;
  sent_ = level;
  sentMs_ = millis();
}

// Works out the change that is waiting and sends it, both at the same instant.
void VolumeControl::changeLoop() {
  const bool holdStep = holdDirection_ && since(stepMs_) >= STEP_MS;
  if (learn_ != LEARN_NO || inFlight_ || !(wantSet_ || wantSteps_ || holdStep)) return;

  int level;
  if (!known(level) || since(amp_.state().volumeMs) > (stopMissed_ && !answersStop_ ? NUDGE_VERIFY_MS : VERIFY_MS)) {
    learn();
    return;
  }

  // If finding out the level turned it down a step or two, count from where it was.
  const int base = nudgedFrom_ > level && nudgedFrom_ <= level + 2 ? nudgedFrom_ : level;
  int next;
  if (wantSteps_) {
    next = base + wantSteps_;
  } else if (wantSet_) {
    if (base != was_) {  // changed in the meantime
      wantSet_ = false;
      failed();
      return;
    }
    next = want_;
  } else {
    next = base + holdDirection_;
  }

  next = constrain(next, 0, limit_);
  if (next > level && amp_.muting()) return;  // first mute, then louder
  if (next != level) {
    if (!amp_.setVolumeNow(next)) return;  // work it out again in the next loop
    sent(next, level);
  }
  nudgedFrom_ = -1;
  if (wantSteps_) wantSteps_ = 0;
  else if (wantSet_) wantSet_ = false;
  else {
    stepMs_ = millis();
    holdSteps_++;
  }
}

bool VolumeControl::set(int level) {
  // Doesn't depend on the current level, so it doesn't have to wait for anything.
  level = constrain(level, 0, limit_);
  int before;
  if (inFlight_ && !elsewhere_) before = level == sent_ ? from_ : -1;  // somewhere on its way to another level
  else if (!known(before)) before = -1;
  if (learn_ == LEARN_NUDGE) amp_.volumeStop();
  if (!amp_.setVolume(level)) return false;  // and leave everything else as it is
  drop();
  learn_ = LEARN_NO;
  limiting_ = false;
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
  for (int ended : endedIds_) if (id != 0 && id == ended) return;  // on a bad connection its stop can overtake it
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
  expire();  // it may be too late
  if (id != 0) {
    endedIds_[ended_] = id;
    ended_ = (ended_ + 1) % 4;
  }
  if (!holdDirection_ || (id != 0 && id != holdId_)) return;
  const int direction = holdDirection_;
  holdDirection_ = 0;
  // Released while the level was still being found out: that was a slow tap.
  if (holdSteps_ == 0) step(direction);
}

void VolumeControl::expire() {
  if (since(keepAliveMs_) > KEEPALIVE_MS || (holdDirection_ > 0 && holdSteps_ >= MAX_HOLD_UP_STEPS)) holdDirection_ = 0;
  // Waiting for a large change to be confirmed can take longer. Then don't forget that
  // someone asked for quieter.
  if (inFlight_ && (wantSteps_ < 0 || (wantSet_ && want_ < was_))) wantMs_ = millis();
  if ((wantSet_ || wantSteps_) && since(wantMs_) > WANT_MS) {
    wantSet_ = false;
    wantSteps_ = 0;
    failed();
  }
}

// Turned above the limit from the front panel or IR remote. First turn it down a little:
// the right direction in any case, and it makes the amp report where it is now. Only if
// that is still above the limit, and nobody is turning it down already, set the limit.
void VolumeControl::limitLoop() {
  int level;
  const bool certain = known(level);
  if (amp_.state().volumeFresh && level > limit_ && !inFlight_ && !limiting_) {
    limiting_ = true;
    limitNudges_ = 0;
    learn_ = LEARN_NO;
  }
  if (!limiting_ || learn_ != LEARN_NO) return;
  if (wantSet_ || wantSteps_) failed();
  drop();

  if (certain && limitNudges_ > 0 && level <= limit_) {
    limiting_ = false;
  } else if (!certain || limitNudges_ == 0 || since(amp_.state().volumeMs) > VERIFY_MS) {
    if (limitNudges_ >= 5) limiting_ = false;  // it doesn't say where it is
    else if (nudge()) limitNudges_++;
  } else if (rising_ || since(reportMs_) >= SETTLE_MS) {
    if (!amp_.setVolumeNow(limit_)) return;
    sent(limit_, level);
    limiting_ = false;
  }
}

bool VolumeControl::setMute(bool on) {
  if (!on && !settled()) return unmute_ = true;
  unmute_ = false;
  return amp_.setMute(on);
}

void VolumeControl::unmuteLoop() {
  if (unmute_ && settled() && amp_.setMute(false)) unmute_ = false;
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
    inFlight_ = relearn_ = limiting_ = false;
    learn_ = LEARN_NO;
    failed();
  }
  wasLost_ = s.noReply;

  if (inFlight_ && since(sentMs_) > replyTime(from_)) {
    inFlight_ = false;
    // Not confirmed. That is normal for the level the amp was already at. Otherwise
    // find out what the level is now.
    if (elsewhere_ || from_ != sent_ || s.volume != sent_) {
      holdDirection_ = 0;
      failed();
      if (s.volume <= limit_) forget();  // above it, limitLoop() has to see that and finds out
      relearn_ = true;
    }
  }

  expire();  // before anything that would act on it
  learnLoop();
  limitLoop();
  changeLoop();
  // Only the change that needed the level may undo the step down, not a later one.
  if (learn_ == LEARN_NO && !wanted()) nudgedFrom_ = -1;
  unmuteLoop();
}

const char* const VolumeControl::BUSY = "Too many commands waiting, try again.";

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
      return set(atoi(d)) ? nullptr : BUSY;
    }
    if (number == 12 && (c[6] == Azur851A::MUTE_ON || c[6] == Azur851A::MUTE_OFF) && c[7] == '\0')
      return setMute(c[6] == Azur851A::MUTE_ON) ? nullptr : BUSY;
  }
  return amp_.sendRaw(line) ? nullptr : BUSY;
}
