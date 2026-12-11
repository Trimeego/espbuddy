// Decides what is showing. The latest message wins. Times are in seconds and always passed in, so tests can skip ahead.
#pragma once
#include <ArduinoJson.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "animator.h"
#include "characters.h"
#include "happening.h"
#include "recipe.h"
#include "sound.h"
#include "weather.h"

class Director {
 public:
  // Starts with the character called `id`, or the first one if there is none. Keep `characters` as long as the director.
  Director(uint32_t seed, const Characters &characters, std::string_view id);

  // Applies a message to POST /api/express. Returns what stopped it, in which case nothing changed.
  // Smaller problems are added to `warnings`. A message with hold_ms holds the display for its caller that long: until
  // then, messages without hold_ms wait, and the newest of them shows when the hold ends. Live follow uses it.
  std::optional<Problem> express(JsonObjectConst message, double now, std::vector<Problem> &warnings);

  // Call after saving a character, in case it is the one showing.
  void character_saved(const CharacterEntry &entry);

  // Plays the reel that a message to POST /api/demo describes, then goes back to what was showing. Any other message stops it.
  void play_demo(JsonObjectConst options, double now, std::vector<Problem> &warnings);
  void stop_demo();
  int demo_scenes() const { return static_cast<int>(reel_.scenes.size()); }
  double demo_seconds() const { return 2 * reel_.title_time() + reel_.each * demo_scenes(); }

  // The weather outside, or none while it is unknown. A character with weather parts rests on its reaction in place of
  // neutral while no message is showing, and plays a condition's gesture when the condition starts. Gestures do not play
  // when the weather first becomes known, unless `announce` (someone chose this weather to see what happens).
  void set_weather(std::optional<weather::Conditions> conditions, double now, bool announce = false);
  const std::optional<weather::Conditions> &weather() const { return weather_; }
  // Whether the face shows a weather reaction now.
  bool reacting() const { return reacting_; }

  // The sky (plans/sky-plan.md, phase 4): while resting, the eyes lean toward `lean`, such as the sun, and on the
  // evening of a full moon the resting face is a little moonstruck. Weather reactions with a gaze or a state of their
  // own, and buddy mode's morning and evening faces, win.
  void set_sky(std::optional<face::Point> lean, bool moonstruck) { lean_ = lean, moonstruck_ = moonstruck; }

  // Buddy mode: a life of its own while nobody is sending anything (docs/decisions/0002-life-mode.md). Off unless set.
  // Times are minutes after local midnight.
  struct Rhythm {
    int wake = 7 * 60, bed = 21 * 60 + 30;
  };
  void set_buddy(std::optional<Rhythm> rhythm) { buddy_ = rhythm; }
  // The local time in minutes after midnight, or -1 while the clock or the time zone is unknown. Call before step().
  void set_clock(int minute) { minute_ = minute; }
  // Where the day is, in buddy mode with a known clock. Off otherwise, and then idle sleep works as without buddy mode.
  enum class Phase { off, day, morning, afternoon, evening, night };
  Phase phase() const;

  // The face falls asleep after this long without a message or touch. 0 for never. In buddy mode with a known clock it
  // stays awake by day, and a face that has had nothing new for this long gives way to resting.
  void set_idle(double seconds) { idle_ = seconds; }
  // Whether the same message again, within ten minutes, wakes Buddy and counts as use. Off: it changes nothing.
  void set_repeats_wake(bool wake) { repeats_wake_ = wake; }
  void keep_awake(double now) { last_active_ = now; }
  bool asleep() const { return asleep_; }
  // Whether someone closed the eyes. Only a tap, two fingers opening them, or a restart ends this sleep.
  bool shut() const { return shut_; }
  // Whether two fingers closed them, rather than POST /api/sleep. The device then dozes until a touch.
  bool shut_by_touch() const { return shut_ && by_touch_; }
  // Closes the eyes as two fingers swiping down do, from POST /api/sleep: the lids slide shut over the face showing, and
  // then it sleeps. Opening slides them up again, and also wakes from idle sleep.
  void close_eyes(bool closed, double now);

  // Call often while a finger is down, with its place on the panel, and once when it lifts.
  // Two fingers close the eyelids by moving down, and open them by moving up. A tap also opens them.
  void touch(std::optional<face::Point> finger, int quarter_turns, double now, std::optional<face::Point> second = {});

  // Focus time: a focused face that counts down its minutes, then celebrates. Programs can't change the face meanwhile,
  // nor in the first kCelebrate seconds of the celebration: the stage refuses them, using focus_blocks(). Touches do
  // nothing then, except a tap on the close button, which ends it, or any tap during the celebration. A long press, one
  // finger held still, opens a picker of lengths on the display, while allow_picker.
  enum class Focus { none, picking, focusing, celebrating };
  static constexpr double kCelebrate = 10, kLongPress = 1.5, kPickerTimeout = 20, kCelebrationStays = 600;
  Focus focus() const { return focus_.phase; }
  void start_focus(double seconds, std::string caption, double now);
  void end_focus(double now);  // early, without celebrating
  // How many seconds until programs may change the face again, or none if they may now.
  std::optional<double> focus_blocks(double now) const;
  void allow_picker(bool allowed) { picker_allowed_ = allowed; }
  // Why a program can't change the face now, in words for people, or "" if it can.
  std::string focus_refusal(double now) const;

  // Happenings (happening.h): something in the world at a time, such as a space-station pass or a game. One shows, the
  // highest priority, while nothing more important does: not in focus time, a demo, or help or error; not over a hold or
  // a program's fresh face (a message in the last kMessageFresh seconds, or one whose duration_ms hasn't ended) unless it
  // is `over_programs`; and not asleep unless it `wakes`. Programs' faces return when it ends. Touch toys play over it.
  static constexpr double kMessageFresh = 120;
  void happen(happening::Happening h, double now);  // adds it, or replaces the one with its id
  void end_happening(std::string_view id, double now);  // now: its `after` shows for its linger
  // Rehearsals are pretend, so they go at once, with nothing after: on a tap while one shows, or when asked to.
  // rehearsals_stopped() is when, so a replay that is still feeding one can stop too.
  void stop_rehearsals(double now);
  double rehearsals_stopped() const { return rehearsals_stopped_; }
  void forget_happening(std::string_view id);
  // A short reaction to something inside a happening, such as a score, over its face for `seconds`, and over programs'
  // faces too. One that can't show now waits, as catch-up, and only the newest kMoments wait. So does the `after` of a
  // happening that ended unseen, if it has `catch_up`.
  static constexpr size_t kMoments = 3;
  void moment(std::string_view id, happening::Face face, double seconds, double now);
  // The id of the happening showing now, or "".
  std::string_view happening_shown() const { return showing_; }

  // Sounds (plans/multi-board-plan.md, phase 4): on boards with a speaker, what the face does can be heard. A new
  // feeling, a gesture or a celebration leaves a cue, the newest winning, and a new feeling over a gesture at the same
  // moment; the device takes it each frame. Celebrations, game moments and errors are loud. Nothing is cued with the
  // sound off, nor, while `quiet`, in buddy mode's night, in focus time, asleep or with the eyes closed.
  struct Cue {
    sound::Name sound;
    bool loud;
  };
  void set_sound(bool on, bool quiet) { sound_on_ = on, sound_quiet_ = quiet; }
  // Whether the board has a speaker. Only then does a two-finger tap mute Buddy: it stays silent, with a small muted
  // speaker in the corner, until a tap on that speaker, mute(false) or a restart. The sound setting stays as it was.
  void set_speaker(bool has) { speaker_ = has; }
  void mute(bool muted) { muted_ = muted && speaker_; }
  bool muted() const { return muted_; }
  // A feeling's sound plays at most this often, so a busy agent's faces don't chatter. Loud ones, gestures and touches
  // always play.
  static constexpr double kFeelingSoundGap = 8;
  std::optional<Cue> take_cue() { return std::exchange(cue_, std::nullopt); }

  // The body of GET /api/state.
  void write_state(JsonObject out, double now) const;

  // The pose to draw now. Call once per frame.
  face::Pose step(double now);
  const face::Character &character() const { return animator_.character(); }
  const std::string &character_id() const { return who_; }
  std::string caption() const {
    return !reel_.scenes.empty() ? reel_.caption : asleep_ ? "" : !showing_.empty() ? happening_caption_ : shown_.caption;
  }

 private:
  struct Step {
    double after;
    std::optional<face::State> state;
    std::optional<float> intensity;
    bool operator==(const Step &) const = default;
  };
  // Everything that a message with a state replaces.
  struct Expression {
    const face::StateWord *word;
    float intensity;
    double started = 0;
    std::vector<Step> steps;
    std::optional<double> ends;
    const face::StateWord *then;
    std::optional<face::Point> gaze;
    std::optional<double> speaks_until;
    std::string caption, caller;
    bool stay_awake = false;
  };
  struct Now {
    face::State state;
    float intensity;
    bool operator==(const Now &) const = default;
  };

  static Expression start(const face::StateWord *word, double now);
  static bool read_steps(JsonVariantConst value, float intensity, std::vector<Step> &steps, std::vector<Problem> &warnings);
  Now current(double now) const;
  void move_lids(float height, double now);  // of two fingers, in pixels from the top
  bool focus_touch(std::optional<face::Point> finger, int quarter_turns, double now, bool two);  // whether focus took it
  void celebrate(double now);
  std::string focus_words(double now) const;  // the countdown under the face
  void wake(double now);    // to neutral, because what showed before is old
  void expire(double now);  // moves on from a face whose time is up
  void show(double now);
  bool urgent() const;  // help or an error is showing
  bool resting() const {
    return shown_.word->state == face::State::neutral && shown_.caption.empty() && shown_.steps.empty();
  }
  bool program_fresh(double now) const;  // a program's face that happenings wait for
  bool show_happening(double now);       // what show() does for happenings; whether one shows
  void lend(const JsonDocument &look, const std::string &id);  // a happening's colors, over the character's own
  void unlend();
  void lend_looks(double now);  // the colors of the happening current, or of one just over
  bool held(double now) const { return now < held_until_; }
  void wear(const face::Character &look);
  bool show_reel(double now);  // false once it is over

  face::Animator animator_;
  const Characters &characters_;
  std::string who_;       // the id of the character showing,
  face::Character look_;  // and a copy of it, because it may be deleted
  face::Character worn_;  // look_ with any overrides
  struct Scene {
    uint8_t who, state;
  };
  // The demo. It has no scenes unless it plays.
  struct Reel {
    std::vector<CharacterEntry> cast;  // copied, because characters can be saved or deleted while it plays
    std::vector<Scene> scenes;
    double started = 0, each = 1;
    float intensity = .9f;
    bool loop = false, speak = false, gestures = false, names = true, states = true;
    std::string title, caption;
    int at = -2;  // the scene showing, with the title before the first (-1) and after the last
    double title_time() const { return title.empty() ? 0 : 2.5; }
  } reel_;
  face::Random random_;
  Expression shown_;
  Now posed_;
  double last_message_ = 0, last_active_ = 0, idle_ = 0;
  std::string last_said_;  // the last message, as sent, when sending it again would change nothing
  double last_heard_ = 0;  // when it last came, ignored or not
  bool repeats_wake_ = false;
  bool asleep_ = false;
  struct {
    bool down = false, woke = false, on_eye = false;
    double since = 0;
    std::optional<face::Point> gaze;
    std::optional<float> lids_from;  // where two fingers would have the eyes fully open
    float lids = 0;                  // how far they closed them, from 0 to 1
    std::optional<face::Point> first, last;  // where one finger went down and is now, for the touch toys
    float path = 0;                          // and how far it travelled
    std::optional<float> two_from;           // where two fingers' middle first was, up and down, and
    float two_moved = 0;                     // how far it has moved since: little, for a two-finger tap
  } finger_;
  // Buddy mode.
  std::optional<Rhythm> buddy_;
  int minute_ = -1;
  Phase was_ = Phase::off;
  double next_yawn_ = 0;
  // A touch toy's face, shown over whatever is showing until `until`.
  struct {
    face::State state = face::State::neutral;
    float intensity = 0;
    double until = 0;
  } play_;
  int taps_ = 0;  // quick taps in a row
  double last_tap_ = 0, stroking_ = 0;  // when the last tap was, and how long strokes have gone on
  bool overlaid_ = false;  // a rest face or a touch toy shows in place of the message's face
  void play(face::State state, float intensity, double seconds, double now);
  bool touch_toys(double now);  // when a finger lifts; whether a toy played
  bool shut_ = false, by_touch_ = false;
  struct {
    Focus phase = Focus::none;
    double started = 0, ends = 0, opened = 0;  // ends: when focusing ends, then when the celebration began
    std::string caption;
  } focus_;
  struct {
    bool down = false, two = false, swallow = false;  // swallow: the long press that opened the picker
    double since = 0;
    face::Point at = {};
  } press_;  // a touch while focus is on
  bool picker_allowed_ = true;
  struct Followed {
    happening::Happening h;
    happening::Phase phase = happening::Phase::waiting;  // when it was last looked at
    bool after_seen = false;
  };
  std::vector<Followed> happenings_;
  struct Moment {
    happening::Face face;
    double seconds;
    bool wakes;
    std::string caller;
    double since = -1;  // when it began showing
    std::string id;       // its happening's
    bool waited = false;  // through a while away
    bool summary = false;
  };
  std::vector<Moment> moments_;  // the first shows next
  void sum_up(const std::string &id, const happening::Face &summary);  // in place of its moments waiting
  std::string missed_ = "While you were away";  // what kept moments waiting, for summaries
  std::optional<double> away_from_;             // since when moments couldn't show
  struct Tail {
    JsonDocument look;
    std::string id;
    double until = 0;
  };
  std::optional<Tail> tail_;  // the colors of a happening just over
  bool team_colors_ = true;   // the character takes a happening's colors
  Now happening_now_{face::State::neutral, 0};
  std::optional<face::Point> happening_gaze_;
  double rehearsals_stopped_ = -1;
  std::string showing_, happening_caption_;  // the happening (or "moment") showing, and its caption
  std::string lent_;                          // whose colors the character wears, or ""
  face::Character unlent_;                    // what it wore before
  std::string holder_;      // the caller holding the display,
  double held_until_ = 0;   // until then
  JsonDocument waiting_;    // the newest message that came during the hold, or null
  std::optional<weather::Conditions> weather_;
  bool reacting_ = false;
  std::optional<face::Point> lean_;
  bool moonstruck_ = false;
  std::optional<Cue> cue_;
  bool sound_on_ = true, sound_quiet_ = true, speaker_ = false, muted_ = false;
  double last_feeling_sound_ = -1e9;
  bool cue(std::optional<sound::Name> sound, bool loud);  // whether it will play
  void play_gesture(face::Gesture g, double now);  // plays it, and cues its sound
  float lids_ = 0;  // catches up with the fingers
  struct {
    double since = -1;  // when the lids started sliding, or -1
    bool closing = false;
  } slide_;  // the lids moving by themselves, for /api/sleep
};
