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
// so if only the second one is answered, the first one got lost.
// Never by turning it down a little: a Volume Down goes on until it is stopped, and a
// real 851A misses a Volume Stop that comes right behind it.
bool VolumeControl::learn() {
  const Azur851A::State& s = amp_.state();
  if (!amp_.volumeStop()) return false;
  learn_ = LEARN_STOP;
  learnMs_ = millis();
  learnReports_ = s.volumeReports;
  learnStops_ = s.stopReports;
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
  // this one has been sent, and then give the reply to Volume Stop some extra time.
  if (pongMs_ == 0) {
    if (amp_.pinging()) learnPongs_ = s.pongs;
    else if (s.pongs != learnPongs_) pongMs_ = millis() | 1;
  }

  if (known(level) && s.volumeReports != learnReports_) {
    learn_ = LEARN_NO;
    stopsMissed_ = 0;
  } else if (s.stopReports != learnStops_ && s.volumeRamp == 0) {
    giveUp();  // it did answer, but it didn't say and it hasn't reported a level before
  } else if (pongMs_ && (int32_t)since(pongMs_) > (int32_t)STOP_REPLY_MS) {
    // Not even the last level can be trusted now. If nobody is waiting for it (any more),
    // leave it at that.
    if (!wanted()) learn_ = LEARN_NO;
    else if (stopsMissed_ >= 2) giveUp();
    else if (learn()) stopsMissed_++;
  } else if (since(learnMs_) > REPLY_MS) {  // no answer at all
    giveUp();
    amp_.volumeStop();
  }
}

// Nothing changes until the amp reports a level, for example because someone turns its knob.
void VolumeControl::giveUp() {
  learn_ = LEARN_NO;
  stopsMissed_ = 0;
  forget();
  drop();
  failed();
}

// ---------------------------------------------------------------- changing it

void VolumeControl::drop() {
  wantSet_ = false;
  wantSteps_ = 0;
  holdDirection_ = 0;
}

// The change that was asked for didn't happen.
void VolumeControl::failed() {
  unmute_ = sound_ = false;
}

void VolumeControl::sent(int level, int before) {
  inFlight_ = true;
  elsewhere_ = false;
  from_ = before;
  sent_ = level;
  sentMs_ = millis();
}

// Works out the change that is waiting and sends it, both at the same instant.
void VolumeControl::changeLoop() {
  const bool holdStep = holdDirection_ && since(stepMs_) >= STEP_MS;
  if (learn_ != LEARN_NO || inFlight_ || !(wantSet_ || wantSteps_ || holdStep)) return;

  int level;
  if (!known(level) || since(amp_.state().volumeMs) > VERIFY_MS) {
    learn();
    return;
  }

  int next;
  if (wantSteps_) {
    next = level + wantSteps_;
  } else if (wantSet_) {
    if (level != was_) {  // changed in the meantime
      wantSet_ = false;
      failed();
      return;
    }
    next = want_;
  } else {
    next = level + holdDirection_;
  }

  next = constrain(next, 0, limit_);
  if (next > level && amp_.muting()) return;  // first mute, then louder
  if (next != level) {
    if (!amp_.setVolumeNow(next)) return;  // work it out again in the next loop
    sent(next, level);
    if (holdSteps_ == 0 || !holdDirection_ || keepMuted_) soundMs_ = millis();
  } else {
    soundMs_ = millis() - UNMUTE_MS;  // at the limit, so the amp won't do it by itself
  }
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
  if (!amp_.setVolume(level)) return false;  // and leave everything else as it is
  drop();
  learn_ = LEARN_NO;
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
  wantSound();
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
  wantSound();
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

// Turned above the limit from the front panel or IR remote. First ask if it still is, or this
// could make it louder. Volume Stop also ends a change that goes on. If it is going down
// already, wait where that ends.
void VolumeControl::limitLoop() {
  const Azur851A::State& s = amp_.state();
  if (!s.volumeFresh || s.volume <= limit_) limitAsked_ = false;
  if (!s.volumeFresh || s.volume <= limit_ || inFlight_) return;
  if (wantSet_ || wantSteps_) failed();
  drop();
  if (learn_ != LEARN_NO) return;
  if (!limitAsked_ || since(s.volumeMs) > VERIFY_MS) {
    if (learn()) limitAsked_ = true;
    return;
  }
  if (!rising_ && since(reportMs_) < SETTLE_MS) return;
  const int level = s.volume;
  if (!amp_.setVolumeNow(limit_)) return;
  sent(limit_, level);
  limitAsked_ = false;
}

bool VolumeControl::setMute(bool on) {
  if (!on && !settled()) return unmute_ = true;
  unmute_ = sound_ = keepMuted_ = false;
  if (on) {
    // What is still waiting would unmute a real 851A. Louder is no use any more. Quieter is:
    // it must not be loud when it is unmuted later. So that goes on, and then it is muted again.
    if (wantSteps_ > 0) wantSteps_ = 0;
    if (holdDirection_ > 0) holdDirection_ = 0;
    if (wantSet_ && want_ > was_) wantSet_ = false;
    keepMuted_ = wanted() || inFlight_;
    soundMs_ = millis();
  }
  return amp_.setMute(on);
}

// Pressing - or + while it is muted also unmutes, after the first step.
void VolumeControl::wantSound() {
  keepMuted_ = false;
  if (amp_.state().mute != 1 || amp_.muting()) return;
  sound_ = true;
  soundMs_ = millis();
}

void VolumeControl::unmuteLoop() {
  if (unmute_ && settled() && amp_.setMute(false)) unmute_ = false;
  if (keepMuted_ && settled() && learn_ == LEARN_NO && since(soundMs_) >= UNMUTE_MS && !amp_.muting()) {
    keepMuted_ = false;
    if (amp_.state().mute == 0) amp_.setMute(true);
  }
  if (amp_.state().mute != 1) sound_ = false;
  if (sound_ && settled() && learn_ == LEARN_NO && since(soundMs_) >= UNMUTE_MS && amp_.setMute(false)) sound_ = false;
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
    if (number == 15) return "Volume Down (#1,15) is blocked: it keeps falling until stopped. Use #1,13,NN.";
    if (number == 13) {
      const char* d = c + 6;
      const size_t n = strlen(d);
      if (n < 1 || n > 2 || !isdigit((unsigned char)d[0]) || (n == 2 && !isdigit((unsigned char)d[1])))
        return "Volume must be 00 to 96.";
      if (atoi(d) > 96) return "Volume must be 00 to 96.";
      return set(atoi(d)) ? nullptr : BUSY;
    }
    if (number == 12 && (c[6] == '0' || c[6] == '1') && c[7] == '\0')
      return setMute(amp_.mutes(c[6])) ? nullptr : BUSY;
  }
  return amp_.sendRaw(line) ? nullptr : BUSY;
}
