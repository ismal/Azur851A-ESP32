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
// so if only the second one is answered, the amp doesn't report its level this way.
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

  if (s.volumeReports != learnReports_ && known(level)) {
    if (learn_ == LEARN_STOP) stopMisses_ = 0;
    learn_ = LEARN_NO;
  } else if (learn_ == LEARN_STOP && pongMs_ && (int32_t)since(pongMs_) > (int32_t)STOP_REPLY_MS) {
    // Nudge the volume, which is reported. Down, so that a lost Volume Stop can never
    // make it louder. Not if the button was released in the meantime.
    const bool nudge = !known(level) && wanted();
    if (nudge && !amp_.volumeDown()) return;  // queue full, try again in the next loop
    if (nudge) amp_.volumeStop();
    learn_ = nudge ? LEARN_NUDGE : LEARN_NO;
    learnMs_ = millis();
    levelMs_ = millis();  // if there is a last report, it is the best there is
    if (stopMisses_ < 255) stopMisses_++;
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

bool VolumeControl::send(int level) {
  int before;
  if (!known(before)) before = -1;
  level = constrain(level, 0, limit_);
  if (!amp_.setVolume(level)) return false;  // queue full
  inFlight_ = true;
  elsewhere_ = false;
  from_ = before;
  sent_ = level;
  sentMs_ = millis();
  return true;
}

// Sends the change that is waiting, if it is time for it. False = the queue is full.
bool VolumeControl::dispatch() {
  if (learn_ != LEARN_NO) return true;

  const bool holdStep = holdDirection_ && since(stepMs_) >= STEP_MS;
  if (inFlight_ || !(wantSet_ || wantSteps_ || holdStep)) return true;

  int level;
  if (!known(level)) return learn();
  if (since(levelMs_) > VERIFY_MS && stopMisses_ < 2) return learn();

  int next;
  if (wantSteps_) next = level + wantSteps_;
  else if (wantSet_) {
    if (level != was_) {  // changed in the meantime
      wantSet_ = false;
      return true;
    }
    next = want_;
  } else next = level + holdDirection_;

  if (constrain(next, 0, limit_) != level && !send(next)) return false;
  if (wantSteps_) wantSteps_ = 0;
  else if (wantSet_) wantSet_ = false;
  else {
    stepMs_ = millis();
    holdSteps_++;
  }
  return true;
}

bool VolumeControl::set(int level) {
  // Doesn't depend on the current level, so it doesn't have to wait for anything.
  drop();
  if (learn_ == LEARN_NUDGE || learn_ == LEARN_NUDGE_STOP) amp_.volumeStop();
  learn_ = LEARN_NO;
  return send(level);
}

bool VolumeControl::setFrom(int was, int level) {
  holdDirection_ = 0;
  if (!wantSet_) {  // otherwise it only moves the level that is already waiting
    wantSet_ = true;
    was_ = was;
  }
  want_ = constrain(level, 0, limit_);
  wantMs_ = millis();
  if (dispatch()) return true;
  wantSet_ = false;
  return false;
}

bool VolumeControl::step(int direction) {
  direction = constrain(direction, -1, 1);
  if (direction == 0) return true;
  wantMs_ = millis();
  if (wantSet_) {
    want_ = constrain(want_ + direction, 0, limit_);
    return true;
  }
  const int before = wantSteps_;
  wantSteps_ = constrain(wantSteps_ + direction, -3, 3);
  if (dispatch()) return true;
  wantSteps_ = before;
  return false;
}

void VolumeControl::holdStart(int direction, int id) {
  holdDirection_ = direction > 0 ? 1 : -1;
  holdId_ = id;
  holdSteps_ = 0;
  keepAliveMs_ = millis();
  stepMs_ = millis() - STEP_MS;
}

void VolumeControl::holdKeepAlive(int id) {
  if (holdDirection_ && id == holdId_) keepAliveMs_ = millis();
}

void VolumeControl::holdEnd(int id) {
  if (id == 0 || id == holdId_) holdDirection_ = 0;
}

void VolumeControl::holdLoop() {
  if (since(keepAliveMs_) > KEEPALIVE_MS || (holdDirection_ > 0 && holdSteps_ >= MAX_HOLD_UP_STEPS)) holdDirection_ = 0;
}

// Turned above the limit from the front panel or IR remote: pull it back down, or to
// the lower level that was asked for in the meantime.
void VolumeControl::limitLoop() {
  const Azur851A::State& s = amp_.state();
  if (!s.volumeFresh || s.volume <= limit_ || since(limitMs_) < 1000) return;
  const int target = inFlight_ ? sent_ : limit_;
  if (!amp_.volumeStop() || !send(target)) return;  // queue full, try again in the next loop
  limitMs_ = millis();
  learn_ = LEARN_NO;
  drop();
}

void VolumeControl::loop() {
  Azur851A::State& s = amp_.state();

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
  if ((wantSet_ || wantSteps_) && since(wantMs_) > WANT_MS) {
    wantSet_ = false;
    wantSteps_ = 0;
  }

  learnLoop();
  holdLoop();
  limitLoop();
  dispatch();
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
