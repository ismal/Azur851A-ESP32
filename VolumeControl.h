#pragma once
#include "Azur851A.h"

// All volume changes go through here, so that the volume can't run away or jump up
// when a phone, the WiFi, this ESP32 or the serial cable fails, or when someone uses
// the knob or the IR remote at the same moment:
//
//  - The amp's Volume Up and Volume Down commands are never used, because they keep going
//    until they are stopped. Every change that was asked for is a "go to level" command, and nothing
//    goes above the limit.
//  - Relative changes (taps, holds, dragging the slider) and the limit are worked out at
//    the instant of sending, from the level that the amp reported last. They never wait
//    in the queue, and the next one waits until the amp has confirmed this one.
//  - If that report is more than a moment old, the amp is asked first. It has no command
//    for that, but answers Volume Stop, some with their level. If there is no level in
//    the answer, the last report still counts, because the amp reports every step. If there
//    is no answer, or nothing was reported before, nothing changes until the amp reports a level.
//  - Unmuting waits until a volume change that was asked for before it is confirmed, and
//    is cancelled if that change doesn't happen. It also waits for the end of a hold on "-".
//  - The volume is not raised while a command to mute is still waiting to be sent.
class VolumeControl {
public:
  VolumeControl(Azur851A& amp, int limit) : amp_(amp), limit_(limit) {}

  bool set(int level);                // go to a level, whatever the volume is now;
                                      // false = refused, too many commands are waiting
  // The same, but only if the volume is `was`. Check that with currentLevel() first: while
  // another setFrom() is waiting, this only moves the level that it goes to.
  void setFrom(int was, int level);
  void step(int direction);           // one step, +1 or -1

  // Keeps stepping while holdKeepAlive() is called. The id tells holds of different
  // phones apart: only the phone that started the last one can keep it going.
  void holdStart(int direction, int id = 0);
  void holdKeepAlive(int id = 0);
  // If it didn't get to a step yet, it counts as a tap. id 0 = whoever started it.
  void holdEnd(int id = 0);

  // Unmuting waits for volume changes that are on their way. If they fail, the amp stays muted.
  bool setMute(bool on);      // false = refused, too many commands are waiting

  // The volume, including changes that are on their way. False = not known for certain.
  bool currentLevel(int& level) const;

  // Sends a raw frame such as "#1,13,20", but not around the volume limit.
  // Returns nullptr when accepted, otherwise a message for the user, or BUSY.
  static const char* const BUSY;
  const char* sendRaw(String line);

  void loop();  // call right after the loop() of the amp

private:
  bool known(int& level) const;
  void sent(int level, int before);
  bool wanted() const { return wantSet_ || wantSteps_ || holdDirection_; }
  bool settled() const { return !(wantSet_ || wantSteps_ || inFlight_ || holdDirection_ < 0 || amp_.state().volume > limit_); }
  void drop();
  void failed();
  uint32_t replyTime(int from) const;
  void forget();
  bool learn();
  void giveUp();
  void learnLoop();
  void expire();
  void unmuteLoop();
  void wantSound();
  void limitLoop();
  void changeLoop();
  void handleReport(int level);

  static const uint32_t KEEPALIVE_MS = 700;   // hold ends when keep-alives stop
  static const uint32_t STEP_MS = 150;        // pace while holding
  static const uint32_t REPLY_MS = 1500;      // the amp must report a change within this time...
  static const uint32_t REPLY_STEP_MS = 60;   // ...plus this for every step, in case it moves gradually
  static const uint32_t STOP_REPLY_MS = 300;  // and answer Volume Stop within this time
  static const uint32_t VERIFY_MS = 500;      // ask again if the last report is older
  static const uint32_t UNMUTE_MS = 300;      // a volume change unmutes a real 851A, which it reports within 150 ms
  static const uint32_t SETTLE_MS = 150;      // the limiter first looks this long if the volume is going down
  static const uint32_t WANT_MS = 3000;       // a change that had to wait longer is dropped
  static const int MAX_HOLD_UP_STEPS = 30;    // one hold can't raise the volume further than this

  Azur851A& amp_;
  const int limit_;

  // The change that was sent and is not confirmed yet
  bool inFlight_ = false;
  int sent_ = 0;
  int from_ = 0;                  // the level before it, or reported on the way; -1 = unknown
  bool elsewhere_ = false;        // meanwhile the volume was also changed by someone else
  uint32_t sentMs_ = 0;           // or when it last came closer

  // Changes that are waiting: a level, if the volume is still was_, or a number of steps
  bool wantSet_ = false;
  int want_ = 0;
  int was_ = 0;
  int wantSteps_ = 0;
  uint32_t wantMs_ = 0;

  int holdDirection_ = 0;         // 0 = no hold
  int holdId_ = 0;
  int endedIds_[4] = {};          // the last holds that were stopped, 0 = none
  uint8_t ended_ = 0;             // where the next one goes
  int holdSteps_ = 0;
  uint32_t keepAliveMs_ = 0;
  uint32_t stepMs_ = 0;

  // Finding out the level
  enum Learn { LEARN_NO, LEARN_STOP } learn_ = LEARN_NO;
  uint32_t learnMs_ = 0;
  uint32_t learnReports_ = 0, learnStops_ = 0, learnPongs_ = 0;
  uint32_t pongMs_ = 0;           // when the second question was answered, 0 = not yet
  bool relearn_ = false;          // find out the level as soon as there is room in the queue
  uint8_t stopsMissed_ = 0;       // times in a row that Volume Stop wasn't answered

  uint32_t seenReports_ = 0;
  uint32_t reportMs_ = 0;         // when the last report was handled
  int lastLevel_ = 0;
  bool rising_ = false;           // the last report was higher than the one before

  bool limitAsked_ = false;       // above the limit, and the amp was asked if it still is
  bool sound_ = false;            // - or + was pressed while it was muted: that must unmute it
  bool keepMuted_ = false;        // the other way round: Mute was pressed while a change was still waiting
  uint32_t soundMs_ = 0;          // since when the amp could have done that by itself
  bool unmute_ = false;           // unmute when the volume has settled
  bool wasLost_ = false;
};
