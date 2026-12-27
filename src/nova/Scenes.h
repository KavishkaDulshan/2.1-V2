#ifndef NOVA_SCENES_H
#define NOVA_SCENES_H

#include "Behaviour.h"

// The reactions of the New theme. Each one has a few short scenes, and Behaviour plays another one every time

struct Step {
    uint16_t ms;
    ExpressionId look;
    int16_t kick;        // Throws the face up or down, pixels a second, negative = up
    int8_t gazeX, gazeY; // Percent. Both 0 = as the expression wants
    Buzz buzz;
    bool blinks;

    constexpr Step(uint16_t ms, ExpressionId look, int16_t kick = 0, int8_t gazeX = 0, int8_t gazeY = 0, Buzz buzz = Buzz::NONE, bool blinks = false)
        : ms(ms), look(look), kick(kick), gazeX(gazeX), gazeY(gazeY), buzz(buzz), blinks(blinks) {}
};

// When a scene may be chosen
enum class Fits : uint8_t { ALWAYS, LIVELY, TIRED, FOND, HURT };

struct Scene {
    const Step* steps;
    uint8_t count;
    Fits fits;
    bool isOneSided; // Looks at something at a certain place. All others are also played mirrored
};

struct ReactionInfo {
    const Scene* scenes;
    uint8_t count;
    Priority priority;
};

namespace scenes {

typedef ExpressionId E;

template <int N>
constexpr Scene scene(const Step (&steps)[N], Fits fits = Fits::ALWAYS, bool isOneSided = false) {
    return {steps, N, fits, isOneSided};
}

// ---------- Touch ----------
static const Step TAP_WINK[]  = {{700, E::WINK, -260, 0, 0, Buzz::TICK}, {700, E::HAPPY}};
static const Step TAP_LOOK[]  = {{450, E::CALM, 0, 0, -90, Buzz::TICK}, {900, E::HAPPY, -160}};
static const Step TAP_HOP[]   = {{320, E::HAPPY, -420, 0, 0, Buzz::TICK}, {900, E::HAPPY, -300}};
static const Step TAP_LOVE[]  = {{450, E::HAPPY, -160, 0, 0, Buzz::TICK}, {1000, E::LOVE}};
static const Scene TAPPED[]   = {scene(TAP_WINK), scene(TAP_LOOK), scene(TAP_HOP, Fits::LIVELY), scene(TAP_LOVE, Fits::FOND)};

static const Step TAPS_STARS[]  = {{2200, E::EXCITED, 0, 0, 0, Buzz::GIGGLE}, {700, E::WINK}};
static const Step TAPS_GIGGLE[] = {{260, E::HAPPY, -300, -50, 0, Buzz::GIGGLE}, {260, E::HAPPY, -300, 50, 0, Buzz::GIGGLE},
                                   {260, E::HAPPY, -300, -50, 0, Buzz::GIGGLE}, {700, E::HAPPY, -200, 0, 0, Buzz::GIGGLE}, {800, E::WINK}};
static const Scene TAPPED_OFTEN[] = {scene(TAPS_STARS), scene(TAPS_GIGGLE)};

// The hand has gone. After a short petting, and after one that got as far as the hearts
static const Step PET_LOOK[]  = {{900, E::CALM, 0, 0, -90}, {900, E::HAPPY}};
static const Step PET_MORE[]  = {{1000, E::CURIOUS, 0, 40, -80}, {800, E::HAPPY}};
static const Scene PETTED[]   = {scene(PET_LOOK), scene(PET_MORE)};
static const Step LOVE_LOOK[] = {{700, E::LOVE}, {1000, E::CALM, 0, 0, -90}, {1100, E::HAPPY}};
static const Step LOVE_WINK[] = {{1000, E::LOVE}, {700, E::WINK}, {800, E::HAPPY}};
static const Scene LOVED[]    = {scene(LOVE_LOOK), scene(LOVE_WINK)};

static const Step STROKE_GIGGLE[] = {{240, E::HAPPY, -260, -70, 0, Buzz::GIGGLE}, {240, E::HAPPY, -260, 70, 0, Buzz::GIGGLE},
                                     {240, E::HAPPY, -260, -70, 0, Buzz::GIGGLE}, {800, E::HAPPY}};
static const Step STROKE_STARS[]  = {{1300, E::EXCITED, 0, 0, 0, Buzz::GIGGLE}, {700, E::HAPPY}};
static const Scene STROKED[]      = {scene(STROKE_GIGGLE), scene(STROKE_STARS)};

// A poke into the left eye. Mirrored for the right one
static const Step POKE_AWAY[]  = {{1500, E::ANGRY, 0, 95, 20, Buzz::GROWL}, {900, E::CALM, 0, 95, 0}};
static const Step POKE_STARE[] = {{700, E::ANGRY, 0, -60, 0, Buzz::GROWL}, {1100, E::ANGRY, 0, 95, 10, Buzz::NONE, true}, {700, E::CALM, 0, 90, 0}};
static const Scene POKED[]     = {scene(POKE_AWAY), scene(POKE_STARE)};

// ---------- Movement ----------
static const Step LIFT_LOOK[]  = {{900, E::SCARED, 420}, {1000, E::CURIOUS}, {1000, E::CALM, 0, -80, 80}, {1200, E::HAPPY}};
static const Step LIFT_DOWN[]  = {{600, E::SCARED, 420}, {1100, E::CALM, 0, 10, 95}, {1600, E::CURIOUS}};
static const Step LIFT_ANGRY[] = {{800, E::SCARED, 420}, {1300, E::ANGRY}};
static const Scene PICKED_UP[] = {scene(LIFT_LOOK), scene(LIFT_DOWN), scene(LIFT_ANGRY, Fits::HURT)};

static const Step SHAKE_GRUMBLE[] = {{1500, E::ANGRY, 0, 0, 0, Buzz::GROWL, true}, {600, E::CALM, 0, 0, 0, Buzz::NONE, true}};
static const Step SHAKE_LOST[]    = {{1300, E::CONFUSED, 0, 0, 0, Buzz::NONE, true}, {1000, E::ANGRY, 0, 0, 0, Buzz::GROWL}};
static const Step SHAKE_FUN[]     = {{1200, E::CONFUSED, 0, 0, 0, Buzz::NONE, true}, {1000, E::HAPPY, -260}};
static const Scene SHAKEN[]       = {scene(SHAKE_GRUMBLE), scene(SHAKE_LOST), scene(SHAKE_FUN, Fits::FOND)};

// ---------- Sounds ----------
static const Step NOISE_ALERT[]   = {{500, E::SCARED, -620}, {500, E::SCARED, 0, -100, -20}, {700, E::SCARED, 0, 100, -20}, {1400, E::ON_GUARD}};
static const Step NOISE_LOOK[]    = {{800, E::SCARED, -620}, {600, E::CALM, 0, -100, -20}, {700, E::CALM, 0, 100, -20}, {1200, E::CURIOUS}};
static const Scene NOISE[]        = {scene(NOISE_ALERT), scene(NOISE_LOOK)};
static const Step PEEK_ONCE[]     = {{1900, E::PEEKING}};
static const Step PEEK_AROUND[]   = {{1000, E::PEEKING, 0, -60, 20}, {1100, E::PEEKING, 0, 70, 20}};
static const Scene NOISE_ASLEEP[] = {scene(PEEK_ONCE), scene(PEEK_AROUND)};

static const Step VOICE_LOOK[]    = {{1500, E::CURIOUS, 0, 60, -50}};
static const Step VOICE_UP[]      = {{600, E::AWAKE, -140}, {1200, E::CALM, 0, 70, -30}};
static const Scene VOICE_NEARBY[] = {scene(VOICE_LOOK), scene(VOICE_UP)};

static const Step CALL_YES[]   = {{900, E::AWAKE, -300, 0, 0, Buzz::TICK}, {1600, E::CURIOUS, 0, 10, -20}};
static const Step CALL_SMILE[] = {{1000, E::AWAKE, -300, 0, 0, Buzz::TICK, true}, {1500, E::HAPPY}};
static const Scene CALLED[]    = {scene(CALL_YES), scene(CALL_SMILE)};

// ---------- Sleep ----------
static const Step WAKE_STRETCH[] = {{900, E::PEEKING, 0, 0, 0, Buzz::GREET}, {1100, E::YAWNING}, {500, E::AWAKE, -200, 0, 0, Buzz::NONE, true}, {1200, E::HAPPY}};
static const Step WAKE_BLINK[]   = {{1100, E::PEEKING, 0, 0, 0, Buzz::GREET}, {600, E::CALM, 0, 10, 20, Buzz::NONE, true},
                                    {600, E::CALM, 0, 0, 0, Buzz::NONE, true}, {1200, E::HAPPY}};
static const Scene WOKEN[]       = {scene(WAKE_STRETCH), scene(WAKE_BLINK)};
static const Step STARTLE_LOST[] = {{500, E::SCARED, -420, 0, 0, Buzz::GREET}, {1100, E::CONFUSED, 0, 0, 0, Buzz::NONE, true}, {1000, E::HAPPY}};
static const Step STARTLE_LOOK[] = {{700, E::SCARED, -420, 0, 0, Buzz::GREET}, {1300, E::CURIOUS, 0, 0, 0, Buzz::NONE, true}};
static const Scene STARTLED[]    = {scene(STARTLE_LOST), scene(STARTLE_LOOK)};

// Together a little shorter than Behaviour::DROWSY_MS
static const Step SLEEP_YAWN[]      = {{1800, E::YAWNING}, {2600, E::SLEEPY}, {1300, E::DROWSY}, {2200, E::SLEEPY}};
static const Step SLEEP_NOD[]       = {{3200, E::SLEEPY}, {1500, E::DROWSY, 0, 0, 0, Buzz::NONE, true}, {3200, E::SLEEPY}};
static const Scene FALLING_ASLEEP[] = {scene(SLEEP_YAWN), scene(SLEEP_NOD)};

// ---------- The rest ----------
static const Step GUARD_AWAKE[]   = {{600, E::AWAKE, -200, 0, 0, Buzz::TICK}};
static const Step GUARD_LOOK[]    = {{500, E::ANGRY, 0, 0, 0, Buzz::TICK, true}};
static const Scene GUARD_STARTS[] = {scene(GUARD_AWAKE), scene(GUARD_LOOK)};

static const Step WIFI_PUZZLED[] = {{1900, E::CONFUSED}};
static const Step WIFI_ICON[]    = {{800, E::CALM, 0, 95, -95}, {1500, E::CONFUSED}}; // The icon is in the upper right corner
static const Scene WIFI_LOST[]   = {scene(WIFI_PUZZLED), scene(WIFI_ICON, Fits::ALWAYS, true)};

static const Step IDLE_AROUND[] = {{1000, E::CALM, 0, -100, 30}, {1000, E::CALM, 0, 100, -40}, {700, E::CALM, 0, 10, 0}};
static const Step IDLE_BORED[]  = {{900, E::CALM, 0, -100, 30}, {900, E::CALM, 0, 100, -40}, {1300, E::CURIOUS}, {1300, E::CONFUSED}};
static const Step IDLE_CLOCK[]  = {{1300, E::CALM, 0, -95, -95}, {500, E::CALM, 0, 10, 0, Buzz::NONE, true}}; // The time is in the upper left corner
static const Step IDLE_DREAM[]  = {{1900, E::CURIOUS}};
static const Step IDLE_SIGH[]   = {{1600, E::CALM, 150, 10, 90}, {600, E::CALM, 0, 10, 0, Buzz::NONE, true}};
static const Step IDLE_HUM[]    = {{330, E::HAPPY, -200, -40, 0}, {330, E::HAPPY, -200, 40, 0}, {330, E::HAPPY, -200, -40, 0}, {700, E::WINK}};
static const Step IDLE_SMILE[]  = {{1500, E::HAPPY}};
static const Step IDLE_YAWN[]   = {{1900, E::YAWNING}, {700, E::CALM, 0, 10, 30, Buzz::NONE, true}};
static const Scene IDLE[]       = {scene(IDLE_AROUND), scene(IDLE_BORED), scene(IDLE_CLOCK, Fits::ALWAYS, true), scene(IDLE_DREAM), scene(IDLE_SIGH),
                                   scene(IDLE_HUM, Fits::LIVELY), scene(IDLE_SMILE, Fits::FOND), scene(IDLE_YAWN, Fits::TIRED)};

template <int N>
constexpr ReactionInfo reaction(const Scene (&list)[N], Priority priority) {
    return {list, N, priority};
}

} // namespace scenes

// In the order of the enum
static const ReactionInfo REACTIONS[(int)Reaction::COUNT] = {
    scenes::reaction(scenes::TAPPED, Priority::TOUCH),
    scenes::reaction(scenes::TAPPED_OFTEN, Priority::TOUCH),
    scenes::reaction(scenes::PETTED, Priority::TOUCH),
    scenes::reaction(scenes::LOVED, Priority::TOUCH),
    scenes::reaction(scenes::STROKED, Priority::TOUCH),
    scenes::reaction(scenes::POKED, Priority::TOUCH),
    scenes::reaction(scenes::PICKED_UP, Priority::MOTION),
    scenes::reaction(scenes::SHAKEN, Priority::TOUCH),
    scenes::reaction(scenes::NOISE, Priority::SOUND),
    scenes::reaction(scenes::NOISE_ASLEEP, Priority::SOUND),
    scenes::reaction(scenes::VOICE_NEARBY, Priority::SOUND),
    scenes::reaction(scenes::CALLED, Priority::TOUCH),
    scenes::reaction(scenes::WOKEN, Priority::WAKING),
    scenes::reaction(scenes::STARTLED, Priority::WAKING),
    scenes::reaction(scenes::FALLING_ASLEEP, Priority::IDLE),
    scenes::reaction(scenes::GUARD_STARTS, Priority::TOUCH),
    scenes::reaction(scenes::WIFI_LOST, Priority::IDLE),
    scenes::reaction(scenes::IDLE, Priority::IDLE),
};

#endif // NOVA_SCENES_H
