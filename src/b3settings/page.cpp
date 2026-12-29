// settings1: the PC SETTINGS page's rows (include/b3settings/page.h).
// The menu model (class Menu: layout, colours, input, animation) is in menu.cpp.
#include "b3settings/page.h"
#include "b3settings/i18n.h"
#include "b3settings/fill.h"   // langfix: texts made from a pattern and values

#include <algorithm>
#include <cctype>
#include <iterator>
#include <cmath>
#include <map>
#include <unordered_map>

namespace b3settings {

namespace {

// chooserivals: the RIVAL rows' slots (RIVALS' CARS Chosen: the game's five; MORE RIVALS' sixth / seventh keep the game's
// pick), and the cars a row lists -- the unlocked ones when the profile is known (in game), else every car (the launcher)
constexpr int kChosenRivalSlots = 5;
std::vector<int> rival_cars_listed(const Env& env) {
    std::vector<int> out;
    for (std::size_t i = 0; i < env.car_names.size(); ++i)
        if (env.car_unlocked.empty() || (i < env.car_unlocked.size() && env.car_unlocked[i])) out.push_back(int(i));
    return out;
}

// Row ids (stable: the menu keeps the focus on a row id across rebuilds).
enum : std::uint32_t {
    kRowPreset = 1, kRowFullscreen, kRowVsync, kRowFrameCap, kRowInterp, kRowHud, kRowFeLayout, kRowMovieFill, kRowLatency, kRowLead, kRowFlight, kRowPauseUnfocused, kRowFastLoading,
    kRowMsaa = 20, kRowFilter, kRowHd, kRowCarDetail, kRowShadows, kRowSkids, kRowSpecular, kRowSun, kRowCoronas, kRowDither, kRowWholeTrack,
    kRowBlur = 40, kRowRadial, kRowBloom, kRowPost, kRowSparks, kRowScrapes, kRowPopcorn, kRowDamage, kRowGlass,
    kRowExtraParticles = 49,   // extraparticles (EFFECTS > CRASHES, after CRASH DEBRIS)
    kRowFov = 60, kRowFovCorrection, kRowCameraDistance, kRowCameraHeight,   // 62 / 63: 1.1 chase camera
    kRowGlyphs = 81, kRowSkipHint, kRowElsewhere, kRowDateFormat = 85,
    kRowPlaylistMode = 90, kRowOtherMusicApps,   // kRowOtherMusicApps = 91: nowplaying1
    kRowCustomMusicVolume = 92,   // musicvol1 (CUSTOM MUSIC VOLUME; after PLAYLIST)
    kRowSoundOutput = 93,         // audioq (SOUND OUTPUT; AUDIO > OUTPUT, first)
    kRowSplitMusic = 95,          // splitmusic (SPLIT SCREEN MUSIC; AUDIO > RACE SOUNDS)
    kRowIntroMusic = 96,          // splitmusic (INTRO MUSIC; after SPLIT SCREEN MUSIC)
    kRowCustomMusicLoudness = 94, // musicloud (CUSTOM MUSIC LOUDNESS; after CUSTOM MUSIC VOLUME)
    kRowFlashes = 120, kRowHudColour, kRowBoostMode, kRowHudSize,   // accessibility (kRowHudSize = 123: textsize1)
    kRowGhost = 130,   // ghost1 (Time Attack ghosts)
    kRowSpeedrunTimer = 140, kRowInstantRestart,   // speedrun1
    kRowPs2Output = 740,   // ps2out (issue #24: GRAPHICS > IMAGE, after DITHER)
    kRowPs2TextureLod = 741,   // texlod (issue #24: GRAPHICS > IMAGE, after TEXTURE FILTERING)
    kRowPs2ReflectionMap = 742,   // spheremap (issue #24: CAR > CAR LOOK, after REFLECTION RESOLUTION)
    kRowTrafficDistance = 743,    // trafficfar (GRAPHICS > WORLD, after DRAW DISTANCE)
    kRowExtraCustomRivals = 747,  // customrivals: RIVALS USE CUSTOM CARS (EXTRAS > SELECT CAR, with CUSTOM or BETA on)
    kRowExtraMixedTraffic = 752,  // mixedtraffic: TRAFFIC IN MIXED (EXTRAS > SELECT OPTIONS, after RIVALS' CARS, with it on)
    kRowRivalExtraPaints = 748,   // rivalpaints: RIVAL EXTRA PAINTS (CAR > RIVALS, after RIVAL PAINT)
    kRowExtraCustomInSeries = 751,   // custcars: CUSTOM CARS IN THEIR SERIES (EXTRAS > SELECT CAR, with CUSTOM on)
    kRowEightColours = 749,       // eightcol: EIGHT COLOURS (CAR > RIVALS, after RIVAL EXTRA PAINTS)
    kRowHdr = 790, kRowHdrPaperWhite = 791, kRowHdrPeak = 792, kRowHdrHighlights = 793,   // hdr (GitHub #44; DISPLAY > HDR)
    kRowRivalCarFirst = 760,      // chooserivals: RIVAL 1..5 (CAR > RIVALS, with RIVALS' CARS on: Chosen's cars), 760-764
    kRowRivalPaintFirst = 770,    // chooserivals: RIVAL 1..5 PAINT, 770-774
    kRowMirrorMode = 430, kRowCrashbreakerAll = 431, kRowCrashbreakerCars = 432,   // gameopts (GAME > GAMEPLAY; 430-439 are gameopts')
    // party1 (530-549)
    kRowPartyCrazyAi = 530, kRowPartyTukTuks = 531, kRowPartyMoonJump = 532, kRowPartyCrash, kRowPartyAiDriver, kRowPartyKamikaze,
    kRowTrafficCheck = 433,   // trafficcheck (GAME > GAMEPLAY: TRAFFIC CHECK (2 PLAYERS); 430-432 are gameopts')
    kRowWreckContact = 434,   // wreckcontact (GAME > GAMEPLAY: WRECK CONTACT, after TRAFFIC CHECK (2 PLAYERS))
    kRowAiCatchup = 680, kRowRivalAggression = 681, kRowRivalFights = 682, kRowTrafficManners = 683,   // aiopts (680-689)
    kRowNemesisAggression = 435,   // nemesisagg (EXTRAS > GAMEPLAY: NEMESIS AGGRESSION, after WRECK CONTACT)
    // trafficboom (EXTRAS > GAMEPLAY, after NEMESIS AGGRESSION): CRASHING MASS, TRAFFIC EXPLOSIONS, BLAST CATCHES RIVALS (with
    // TRAFFIC EXPLOSIONS on), CRASHBREAKER TIERS
    kRowCrashMass = 436, kRowTrafficExplosions = 437, kRowExplosionRivals = 438, kRowCrashbreakerTiers = 439,
    kRowRumble = 150, kRowRumbleStrength, kRowRumbleTriggers,   // rumble1 (controller rumble)
    kRowAnalogPedals = 272,   // 1.0.1 ANALOG TRIGGERS
    kRowStickDeadZone = 273,  // deadzone (1.4.1) STICK DEAD ZONE (CONTROLS > DRIVING)
    kRowGarageCamera = 290,   // garagecam1 (GARAGE CAMERA; CAR > GARAGE, first)
    kRowBootTo = 470, kRowIdlePause = 471, kRowLongEventEnd = 472,   // gamemods1 (470-489 gamemods1's)
    kRowOrbitCamera = 440,    // orbitcam1 (ORBIT CAMERA; DISPLAY > CAMERA, after CAMERA HEIGHT; 440-444 orbitcam's)
    kRowRpmMeter = 450, kRowBoostShake = 451,   // hudmods (DISPLAY > RACE HUD; 450-459 hudmods')
    kRowTakedownPitch = 452,                    // hudmods (AUDIO > SOUND)
    kRowBoostMessages = 454,                    // issue #43 (DISPLAY > RACE HUD)
    kRowPopups = 457,                           // POP-UPS (DISPLAY > RACE HUD, after BOOST MESSAGES)
    kRowDjSingleEvent = 455,                    // issue #42 (AUDIO > DJ); 456 DJ TALKS: page.h kRowDjTiming
    kRowBoostMusic = 453,                       // boostmusic (AUDIO > RACE SOUNDS, after TAKEDOWN STREAK PITCH)
    kRowOrbitStyle = 441,     // orbitcam2 (ORBIT STYLE: Look / Swing; after ORBIT CAMERA)
    kRowOrbitReturn = 442,    // gh36 (ORBIT RETURN: Eased / Quick / Instant; after ORBIT STYLE)
    kRowBonnetCamera = 745, kRowRearMirror = 746,   // incar: BONNET CAMERA, REAR-VIEW MIRROR (DISPLAY > CAMERA, after CRASH CAMERA)
    kRowCameraRoll = 460,     // camroll1 (CAMERA ROLL; DISPLAY > CAMERA, after ORBIT STYLE; 460-469 betacam's)
    kRowFinishCamera = 461,   // finishcam1 (FINISH CAMERA; DISPLAY > CAMERA, after CAMERA ROLL)
    kRowTakedownCamera = 462, // takedowncam (TAKEDOWN CAMERA: held back for a later update, not shown; the id reserved)
    kRowCrashCamera = 500,    // options3 (CRASH CAMERA; DISPLAY > CAMERA, after ORBIT CAMERA; 500-529 options3's)
    kRowReplayCameraCuts = 660,   // replaycams (REPLAY CAMERA CUTS; DISPLAY > CAMERA, after CRASH CAMERA; 660-669 replaycams')
    kRowDeformation = 502,    // options3 (DEFORMATION; GAME > GAMEPLAY, last)
    kRowDriverLabels = 501,   // options3 (DRIVER LABELS; GAME > INTERFACE, after FPS COUNTER POSITION)
    kRowRecordReplays = 160,   // replay1 (replay files)
    kRowRaceReplay = 620,      // replayview (RACE REPLAY; EXTRAS > REPLAYS; 620-629 replayview's)
    kRowDeveloperMods = 170,   // tune4 (the tuning console)
    kRowSplitLayout = 180,     // splitlayout1 (the 2-player split screen's layout; DISPLAY > LAYOUT)
    kRowCarPaint = 280, kRowPaintRed, kRowPaintGreen, kRowPaintBlue, kRowDecals,   // carpaint (CAR > CAR PAINT)
    kRowPaintFinish = 285, kRowP2Paint, kRowP2Red, kRowP2Green, kRowP2Blue,           // padpaint (FINISH; PLAYER 2 CAR PAINT)
    kRowRivalPaint = 296,     // gh35 (RIVAL PAINT; CAR > RIVALS, after player 2's paint)
    kRowNemesis = 298,        // nemesis (NEMESIS; CAR > RIVALS, after RIVAL PAINT)
    kRowHeadlightDamage = 297,   // gh37 (HEADLIGHT DAMAGE; CAR > CAR LOOK, after TURN SIGNALS)
    kRowP2Decals = 291,                                                              // (290: GARAGE CAMERA)
    kRowPaintPreset = 292, kRowP2PaintPreset = 293,   // settingsui: COLOUR / P2 COLOUR (CAR > CAR PAINT: the ready colours)
    kRowBoostElsewhere = 124,                         // settingsui: GAME > ACCESSIBILITY's pointer to CONTROLS > DRIVING > BOOST
    kRowTimeOfDay = 370, kRowMoon, kRowSurfaceDetail, kRowAmbientOcclusion,   // night (GRAPHICS > LIGHTING, after WORLD; 300-351: page.h CONTROLS)
    kRowHudFilter = 395,    // issue #24 (HUD FILTER; DISPLAY > LAYOUT, after RACE HUD LAYOUT)
    kRowSunShadows = 390,   // sunshadow (GRAPHICS > LIGHTING, after AMBIENT OCCLUSION; 390-394 are sunshadow's)
    kRowTunnelLights = 374,   // nightfix (TUNNEL LIGHTS; GRAPHICS > LIGHTING, after SUN SHADOWS)
    kRowRoadArrows = 375,     // arrowglow (ROAD ARROWS AT NIGHT; GRAPHICS > LIGHTING, after MOON, with EXTRAS' NIGHT)
    kRowWindowLight = 376,    // windowtint (WINDOW LIGHT COLOUR; after ROAD ARROWS AT NIGHT, with EXTRAS' NIGHT)
    kRowRoadReflections = 377,   // roadrefl (ROAD REFLECTIONS; GRAPHICS > WORLD, after ROAD SHINE)
    kRowLampShadows = 378,       // nightshadow (LAMP SHADOWS; GRAPHICS > LIGHTING after PROP SHADOWS, with EXTRAS' NIGHT)
    kRowHeadlightBeams = 379,    // headbeam (HEADLIGHT BEAMS; after LAMP SHADOWS, with EXTRAS' NIGHT)
    kRowLampHaze = 386,          // lamphaze (LAMP HAZE; after HEADLIGHT BEAMS, with EXTRAS' NIGHT; 380-382 are page.h's actions)
    kRowWeather = 650,        // weather (WEATHER; GRAPHICS > LIGHTING, after TUNNEL LIGHTS; 650-659 are weather's)
    kRowRainVolume = 651,     // weather (RAIN VOLUME: AUDIO, held back with WEATHER)
    kRowAdaptiveTriggers = 190, kRowAdaptiveStrength,   // pad1 (DualSense adaptive triggers; CONTROLS > FEEDBACK)
    kRowSeriesShoulders = 200,   // carsel1 (car series on L1 / R1; CAR > GARAGE)
    kRowCarStats = 490, kRowTurnSignals = 491, kRowRoadRageParts = 492,   // carstats1 / blinkers1 / rrparts1 (490-499 kept for them)
    kRowLauncherAtStart = 210,   // launchskip1 (OPEN THE LAUNCHER AT START; GAME > STARTING AND LOADING)
    kRowBatterySaver = 245, kRowRenderScale = 246, kRowUpscaling = 247,   // 247: 1.1 UPSCALING      // effects2 (BATTERY SAVER; DISPLAY > WINDOW)
    kRowCarReflect = 235,        // reflect1 (CAR REFLECTIONS; CAR > CAR LOOK, after CAR DETAIL)
    kRowReflectDistance = 610, kRowReflectDetail = 611, kRowReflectUpdate = 612,   // reflect2 (after CAR REFLECTIONS; 610-619 kept)
    kRowReflectResolution = 614,   // reflect2 D (REFLECTION RESOLUTION, after REFLECTION UPDATE)
    kRowPropShadows = 613,       // propshadow1 (PROP SHADOWS; GRAPHICS > LIGHTING, after SUN SHADOWS)
    kRowBloomLevel = 260,        // bloom2 (BLOOM: Off / Soft / Standard; replaces the on / off toggle kRowBloom on the page)
    kRowFps = 255, kRowFpsCorner,   // fpsoverlay2 (FPS COUNTER and its corner; GAME > INTERFACE)
    kRowSpeedUnits = 220, kRowPhotoRow = 240,   // units1 (SPEED UNITS; GAME > LANGUAGE AND UNITS)
    kRowSettingsBack = 241,      // settingsback (SETTINGS BACK BUTTON; GAME > INTERFACE, after PHOTO MODE IN PAUSE MENU)
    kRowXboxTextures = 383,      // xboximport (XBOX TEXTURES; GRAPHICS > TEXTURES, after HD TEXTURES)
    kRowHdMemory = 389,          // texpack (HD TEXTURE MEMORY; GRAPHICS > TEXTURES, after XBOX TEXTURES)
    kRowProfile = 110, kRowSaveFolder, kRowSaveStatus,   // save1 (the actions: page.h kAction*)
    // extras (EXTRAS; 700-729): SINGLE EVENT, SELECT OPTIONS' rows one by one, SELECT CAR
    kRowExtraEliminator = 700, kRowExtraMoreRivals = 701,
    kRowExtraTraffic = 702, kRowExtraLaps, kRowExtraTimedElimination, kRowExtraTransmission, kRowExtraStart, kRowExtraRivalStyle,
    kRowExtraBurnoutPoints, kRowExtraTimeLimit, kRowExtraTrafficPattern, kRowExtraRivalsCars, kRowExtraTrafficCheck,   // 702-712
    kRowExtraHeavyweights = 713, kRowExtraTrafficSeries, kRowExtraCustomCars, kRowExtraBetaCars, kRowExtraCarViewer,   // 713-717
    kRowExtraRoadRageRivals = 718,
    kRowExtraNight = 719, kRowExtraRain = 720, kRowNightWorldTour = 721, kRowRainWorldTour = 722,   // EXTRAS > NIGHT AND RAIN (EXPERIMENTAL until 1.6.0)
    kRowExtraWorldTourCars = 723,   // wtextra: EXTRA CARS IN WORLD TOUR (SELECT CAR, with CUSTOM or BETA on)
    kRowWorldTourTraffic = 724, kRowWorldTourTrafficCheck = 725,   // wttraffic: the WORLD TOUR section
    kRowWorldTourRivalColours = 750,   // wtcolours: RIVAL COLOURS IN WORLD TOUR (after TRAFFIC CHECK IN WORLD TOUR)
    kRowAchievementPopups = 727,   // records5: ACHIEVEMENT POPUPS (EXTRAS > PROGRESS, after RECORDS WITH EXTRAS)
    kRowPartyModesCount = 728,     // achl10n: PARTY MODES PROGRESS (EXTRAS > PROGRESS, after RECORDS WITH EXTRAS)
    kRowRainStrength = 729,   // rainwet: RAIN STRENGTH (EXTRAS > NIGHT AND RAIN, with RAIN on; 730 was WIPERS, taken out)
    kRowTrackShowroom = 731,       // trackroom: TRACK SHOWROOM (EXTRAS > SELECT CAR, after CAR VIEWER)
    kRowUnlockEverything = 780,    // unlockall: UNLOCK EVERYTHING (EXTRAS > PROGRESS, after PARTY MODES PROGRESS)
    kRowExtrasCount = 726,   // extrascount: RECORDS WITH EXTRAS (records3; was EXTRAS COUNT FOR PROGRESS; the PROGRESS section)
    kSection = 0xFFFF0000u,
};

// extras: a SELECT OPTIONS row's setting by its EXTRAS row id
bool* extra_row_field(Settings& s, std::uint32_t id) {
    switch (id) {
    case kRowExtraTraffic: return &s.extra_traffic;
    case kRowExtraLaps: return &s.extra_laps;
    case kRowExtraRoadRageRivals: return &s.extra_road_rage_rivals;
    case kRowExtraTimedElimination: return &s.extra_timed_elimination;
    case kRowExtraTransmission: return &s.extra_transmission;
    case kRowExtraStart: return &s.extra_start;
    case kRowExtraRivalStyle: return &s.extra_rival_style;
    case kRowExtraBurnoutPoints: return &s.extra_burnout_points;
    case kRowExtraTimeLimit: return &s.extra_time_limit;
    case kRowExtraTrafficPattern: return &s.extra_traffic_pattern;
    case kRowExtraRivalsCars: return &s.extra_rivals_cars;
    case kRowExtraTrafficCheck: return &s.extra_traffic_check;
    case kRowExtraEliminator: return &s.extra_eliminator;
    case kRowExtraMoreRivals: return &s.extra_more_rivals;
    case kRowExtraHeavyweights: return &s.extra_heavyweights;
    case kRowExtraTrafficSeries: return &s.extra_traffic_series;
    case kRowExtraCarViewer: return &s.extra_car_viewer;
    case kRowExtraWorldTourCars: return &s.extra_world_tour_cars;
    case kRowExtraCustomRivals: return &s.extra_custom_rivals;
    case kRowExtraMixedTraffic: return &s.extra_mixed_traffic;   // mixedtraffic
    case kRowExtraCustomInSeries: return &s.extra_custom_in_series;   // custcars
    case kRowExtrasCount: return &s.extras_count;
    case kRowExtraNight: return &s.extra_night;
    case kRowExtraRain: return &s.extra_rain;
    default: return nullptr;
    }
}
bool extra_row_on(const Settings& s, std::uint32_t id) {
    bool* f = extra_row_field(const_cast<Settings&>(s), id);
    return f && *f;
}

const int kCaps[] = {kFrameCapAuto, 0, 30, 60, 120, 144, 165, 240};   // slowcpu: Auto first
// carpaint: the paint sliders' levels, 0 .. 255 in steps of 15
constexpr int kPaintStep = 15;
constexpr std::size_t kPaintLevels = 255 / kPaintStep + 1;

// nowplaying1: OTHER MUSIC APPS' description (the launcher's Music page shows the same row)
std::string other_music_apps_text(const Settings& s, const Env& env) {
#if defined(__APPLE__)
    (void)s;
    (void)env;
    return "Not available on macOS: it has no public way for a game to read what another app is playing.";
#else
    std::string d = "Shows the song another app plays (Spotify, a browser, any player in the system's media controls) "
                    "in the EA TRAX popup when the song changes. While it plays, the game's own music is silent and the "
                    "game's music skip button skips that app's song. Its sound stays in that app.";
    if (s.other_music_apps && !env.now_playing.empty()) d += " Now: " + env.now_playing + ".";
    return d;
#endif
}
// mac5: BUTTON PROMPTS' values in the page's order (the ini's values: 6, the PS4 / PS5 style, came last; src/b3replay/prompts.h PromptMode)
const int kPromptOrder[] = {0, 1, 6, 2, 3, 4, 5};
const int kAggrOrder[] = {1, 2, 0, 3};      // aiopts: RIVAL AGGRESSION's page order (Off, Low, Game's, High) as stored values
const int kFightsOrder[] = {1, 0, 2};       // aiopts: RIVAL FIGHTS' (Off, Game's, More)
const int kMannersOrder[] = {1, 0, 2, 3};   // aiopts: TRAFFIC MANNERS' (Off, Game's, Polite, Polite, no lane changes)
const int kDeformOrder[] = {1, 2, 0, 3, 4};   // options3: DEFORMATION's page order (None, 50%, 100%, 150%, 200%) as stored values
const int kMsaa[] = {1, 2, 4, 8};
const Preset kPresets[] = {Preset::kPs2, Preset::kLow, Preset::kMedium, Preset::kHigh, Preset::kUltra, Preset::kCustom};
constexpr const char* kRestart = " Applies at the next start.";

Row section(std::uint32_t id, std::string label) {
    Row r;
    r.id = kSection + id;
    r.kind = RowKind::kSection;
    r.label = std::move(label);
    return r;
}
Row toggle(std::uint32_t id, std::string label, bool on, std::string desc) {
    Row r;
    r.id = id;
    r.kind = RowKind::kToggle;
    r.label = std::move(label);
    r.values = {"Off", "On"};
    r.value = on ? 1 : 0;
    r.description = std::move(desc);
    return r;
}
Row choice(std::uint32_t id, std::string label, std::vector<std::string> values, std::size_t value, std::string desc) {
    Row r;
    r.id = id;
    r.kind = RowKind::kChoice;
    r.label = std::move(label);
    r.values = std::move(values);
    r.value = std::min(value, r.values.empty() ? std::size_t(0) : r.values.size() - 1);
    r.description = std::move(desc);
    return r;
}
Row slider(std::uint32_t id, std::string label, std::size_t levels, std::size_t value, std::string text, std::string desc) {
    Row r;
    r.id = id;
    r.kind = RowKind::kSlider;
    r.label = std::move(label);
    r.levels = levels;
    r.value = std::min(value, levels - 1);
    r.level_text = std::move(text);
    r.description = std::move(desc);
    return r;
}
Row note(std::uint32_t id, std::string label, std::string value, std::string desc) {
    Row r;
    r.id = id;
    r.kind = RowKind::kAction;
    r.label = std::move(label);
    r.values = {std::move(value)};
    r.description = std::move(desc);
    r.disabled = true;
    return r;
}
template <class T, std::size_t N> std::size_t index_of(const T (&a)[N], T v) {
    for (std::size_t i = 0; i < N; ++i) if (a[i] == v) return i;
    return 0;
}
std::size_t fov_level(int fov) { return fov <= 0 ? std::size_t((kGameFov - kFovMin) / kFovStep) : std::size_t((std::clamp(fov, kFovMin, kFovMax) - kFovMin) / kFovStep); }
int fov_of_level(std::size_t level) {
    const int deg = kFovMin + int(level) * kFovStep;
    return deg == kGameFov ? 0 : std::min(deg, kFovMax);
}

// settingsui: FRAME RATE LIMIT's values: the page's, and the ini's own value among them when it is another (90 written
// by hand shows as 90, not as Unlimited; apply_edit reads the same list from the same settings)
std::vector<int> frame_caps(int current) {
    std::vector<int> caps(std::begin(kCaps), std::end(kCaps));
    if (current > 0 && std::find(caps.begin(), caps.end(), current) == caps.end())
        caps.insert(std::upper_bound(caps.begin() + 2, caps.end(), current), current);   // (after Auto and Unlimited)
    return caps;
}

// settingsui: the paint's ready colours (COLOUR / P2 COLOUR, above the RGB rows); each channel a step of the sliders'
struct PaintPreset { const char* name; int r, g, b; };
constexpr PaintPreset kPaintPresets[] = {
    {"Red", 225, 30, 30},    {"Orange", 255, 120, 0},  {"Yellow", 255, 210, 0},   {"Green", 30, 165, 60},    {"Blue", 30, 90, 225},
    {"Purple", 120, 45, 180}, {"Pink", 240, 90, 165},  {"White", 240, 240, 240}, {"Silver", 165, 165, 180}, {"Black", 15, 15, 15},
};
constexpr std::size_t kPaintPresetCount = std::size(kPaintPresets);
// The preset the colour is, or kPaintPresetCount (Custom: a colour of the player's own)
std::size_t paint_preset_index(const int rgb[3]) {
    for (std::size_t k = 0; k < kPaintPresetCount; ++k)
        if (kPaintPresets[k].r == rgb[0] && kPaintPresets[k].g == rgb[1] && kPaintPresets[k].b == rgb[2]) return k;
    return kPaintPresetCount;
}
// The row's values: the presets, and Custom after them only while the colour is none of them (so left / right step
// through the presets alone)
std::vector<std::string> paint_preset_names(const int rgb[3]) {
    std::vector<std::string> v;
    for (const PaintPreset& p : kPaintPresets) v.push_back(p.name);
    if (paint_preset_index(rgb) == kPaintPresetCount) v.push_back("Custom");
    return v;
}
// paint2
const char* const kLayerNames[kPaintLayers] = {"Body", "Decals", "Wheels", "Boost glow"};
// A layer's COLOUR row: Game, the ready colours, and Custom while the colour is none of them; chips: Game none (-2)
Row layer_colour_row(const Settings& s0, int player, int layer, std::uint32_t id, const char* label, const char* desc) {
    Settings& s = const_cast<Settings&>(s0);   // (read only here)
    const PaintLayerRef L = paint_layer(s, player, layer);
    const int rgb[3] = {*L.rgb[0], *L.rgb[1], *L.rgb[2]};
    std::vector<std::string> values{"Game"};
    for (const std::string& n : paint_preset_names(rgb)) values.push_back(n);
    const std::size_t preset = paint_preset_index(rgb);
    const std::size_t value = *L.custom != 1 ? 0 : preset < kPaintPresetCount ? preset + 1 : values.size() - 1;
    Row r = choice(id, label, values, value, desc);
    std::int32_t sw = 0;
    for (int k = 0; k < 3; ++k) sw = sw << 8 | std::clamp(rgb[k], 0, 255);
    r.swatch = *L.custom == 1 ? sw : -1;
    r.chips.push_back(-2);
    for (std::int32_t c : paint_preset_colours()) r.chips.push_back(c);
    if (r.chips.size() < values.size()) r.chips.push_back(sw);
    return r;
}

// settingsui: nine tabs (AUDIO its own). Measured with the game's GlobalFont at the tab bar's size (4:3): with each tab
// as wide as its label needs (menu.cpp tab_edges) every language's labels stay above the 75 % shrink floor, French the
// least at 82 %, German 94 % (equal widths would cut nine tabs in every language, even English's CONTROLS at 72 %).
// false is the fallback of eight, the music section at the end of GAME
constexpr bool kAudioTab = true;

// AUDIO: where the game's own volumes are, then the music folder (the game's page; the launcher: its Music page)
void audio_rows(Tab& t, const Settings& s, const Env& env) {
    t.rows.push_back(note(kRowElsewhere, "VOLUMES AND DJ", "Driver Details",
                          "The game's own sound: RADIO VOLUME, the effects, the speech and the DJ are in DRIVER DETAILS > SETTINGS > AUDIO."));
    // audioq (src/audio/spu2_mixer_impl.h Limiter): the final output's loud moments
    t.rows.push_back(section(15, "OUTPUT"));
    t.rows.push_back(choice(kRowSoundOutput, "SOUND OUTPUT", {"Clean", "Original", "Enhanced"}, std::size_t(std::clamp(s.sound_output, 0, 2)),
                            "Clean: the loudest moments (a crash over the engines and the music) are turned down for an instant "
                            "instead of clipping. Original: the PS2's own output, which crackles when it clips. Enhanced: Clean, "
                            "with every sound resampled more finely than the PS2 did, for clearer high notes. The game is unchanged."));
    // hudmods (tools/native/takedown_pitch.h; remaster-features §29): sound only, off by default
    t.rows.push_back(section(44, "RACE SOUNDS"));
    t.rows.push_back(toggle(kRowTakedownPitch, "TAKEDOWN STREAK PITCH", s.takedown_pitch,
                            "On: outside World Tour, each takedown after your 10th since your last crash sounds higher, "
                            "as World Tour's takedown targets do. A crash starts the count again. Sound only."));
    // boostmusic (src/audio/boost_music.h; Nova's idea): the music fuller while boosting, sound only, off by default
    t.rows.push_back(toggle(kRowBoostMusic, "BOOST MUSIC", s.boost_music,
                            "On: while you boost, the music gets fuller, its bass and instruments coming up, as in Burnout 2. "
                            "The game's songs and your own alike. Sound only."));
    // splitmusic (tools/native/split_music.h): here and not in MUSIC, so the launcher's page has them too
    t.rows.push_back(toggle(kRowSplitMusic, "SPLIT SCREEN MUSIC", s.split_music,
                            "On: the radio keeps playing in a two-player race. Off: no music in split screen, as in the game. Live."));
    t.rows.push_back(toggle(kRowIntroMusic, "INTRO MUSIC", s.intro_music,
                            "On: the song starts in the intro before the race, in World Tour after the DJ. "
                            "In split screen this needs SPLIT SCREEN MUSIC. "
                            "Off: the song starts when you drive off, as in the game. From the next race."));
    // issues #42 / #20 (tools/native/dj_modes.h): the Crash FM DJ, sound only, the game's by default
    t.rows.push_back(section(53, "DJ"));
    t.rows.push_back(toggle(kRowDjSingleEvent, "DJ IN SINGLE EVENT", s.dj_single_event,
                            "On: the DJ also talks in Single Event races, as in World Tour (not in Crash events). "
                            "Sound only."));
    if (env.game_dj >= 0)
        t.rows.push_back(choice(kRowDjTiming, "DJ TALKS", {"Any time", "Between songs", "Never"},
                                std::size_t(env.game_dj == 0 ? 2 : std::clamp(s.dj_timing, 0, 1)),
                                "Any time: the game's way, the DJ also breaks into a song now and then. Between songs: only "
                                "before the race and between two songs, never over one. Never: the game's own DJ option off "
                                "(also DRIVER DETAILS > SETTINGS > AUDIO). Sound only."));
    else
        t.rows.push_back(choice(kRowDjTiming, "DJ TALKS", {"Any time", "Between songs"}, std::size_t(std::clamp(s.dj_timing, 0, 1)),
                                "Any time: the game's way, the DJ also breaks into a song now and then. Between songs: only "
                                "before the race and between two songs, never over one. To silence him, turn the DJ off in the "
                                "game (DRIVER DETAILS > SETTINGS > AUDIO). Sound only."));
    if (s.extra_rain) {   // extras: RAIN on: its rain's sound (0..200 %, steps of 10)
        const int pct = std::clamp(s.rain_volume, 0, 200);
        t.rows.push_back(slider(kRowRainVolume, "RAIN VOLUME", 21, std::size_t(pct / 10), std::to_string(pct) + "%",
                                "The rain's sound, on top of the game's own EFFECTS volume."));
    }
    if (env.launcher) {
        t.rows.push_back(section(12, "MUSIC"));
        Row page = note(kActionOpenMusic, "MUSIC FOLDER", "Music",
                        "The launcher's Music page: your own music folder, the playlist, its volume and other music apps.");
        page.disabled = false;
        t.rows.push_back(page);
        return;
    }
    if (!env.music) return;   // the custom soundtrack (remaster-features §6; a host that plays it: native_play)
    t.rows.push_back(section(12, "MUSIC"));
    std::string name = "None";
    if (!s.music_folder.empty()) {
        std::string d = s.music_folder;
        while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
        const std::size_t cut = d.find_last_of("/\\");
        name = cut == std::string::npos ? d : d.substr(cut + 1);
    }
    std::string desc = "Your own music: a folder of MP3, FLAC, Ogg Vorbis or WAV files (subfolders too). The EA TRAX "
                       "popup shows each song's title, artist and album. RADIO VOLUME and the DJ stay in Driver Details.";
    if (!s.music_folder.empty()) desc += " Chosen: " + s.music_folder + ".";
    if (!env.music_status.empty()) desc += " " + env.music_status;
    Row pick = note(kActionChooseMusic, "MUSIC FOLDER", name, desc);
    pick.disabled = false;
    t.rows.push_back(pick);
    if (!s.music_folder.empty()) {
        Row none = note(kActionClearMusic, "REMOVE MUSIC FOLDER", "Remove", "Stop using the chosen folder (the files stay).");
        none.disabled = false;
        t.rows.push_back(none);
    }
    t.rows.push_back(choice(kRowPlaylistMode, "PLAYLIST", {"EA Trax only", "Custom only", "Mixed"}, std::size_t(std::clamp(s.playlist_mode, 0, 2)),
                            "Which songs the radio plays: the game's EA TRAX songs, the songs of your music folder, or "
                            "both. Your songs are listed after the game's on its EA TRAX page (2000 at most), each set like "
                            "the game's songs. Custom only skips the game's songs. The game's shuffle setting applies to "
                            "your songs too. From the next song."));
    {   // musicvol1 (tools/native/custom_soundtrack.h): the custom songs' own level, on top of RADIO VOLUME
        const int pct = std::clamp(s.custom_music_volume, 0, 200) / 10 * 10;
        t.rows.push_back(slider(kRowCustomMusicVolume, "CUSTOM MUSIC VOLUME", 21, std::size_t(pct / 10), std::to_string(pct) + "%",
                                "How loud your own songs play, on top of RADIO VOLUME. They follow RADIO VOLUME (DRIVER "
                                "DETAILS > SETTINGS > AUDIO) and the radio's fades like the game's songs. At 100% a song "
                                "plays as loud as the game plays its own songs. A limiter keeps loud songs from clipping. "
                                "The game's songs and the DJ do not change. Live."));
    }
    // musicloud (tools/native/custom_soundtrack.h, b3music::LoudnessService): each song brought to the game's level
    t.rows.push_back(choice(kRowCustomMusicLoudness, "CUSTOM MUSIC LOUDNESS", {"Off", "Even out"},
                            std::size_t(std::clamp(s.custom_music_loudness, 0, 1)),
                            "Even out: each of your songs is measured once (in the background; kept for the next start) "
                            "and played as loud as the game's own songs, so a quiet file and a loud one sound alike. "
                            "A quiet song with loud peaks is raised only a little. Off: each file plays at its own "
                            "level. Live."));
    // nowplaying1 (tools/native/now_playing_popup.h): the system's now-playing interface, drawn only
    Row apps = choice(kRowOtherMusicApps, "OTHER MUSIC APPS", {"Off", "Show now playing"},
                      std::size_t(std::clamp(s.other_music_apps, 0, 1)), other_music_apps_text(s, env));
#if defined(__APPLE__)
    apps.disabled = true;   // no reader on macOS (src/native/now_playing.h)
#endif
    t.rows.push_back(apps);
}

}  // namespace

// settingsui (2026-11-20): nine tabs, each row where a player looks for it (every row id and ini key as before; only the
// tab, the section and a few labels moved): DISPLAY (the window, the layouts, the camera, the frame pacing), GRAPHICS
// (the quality preset first: it sets the rows of this tab and EFFECTS), EFFECTS, CAR (the paint, the car's look, the car
// pages), CONTROLS (feedback, driving, the bindings, the gyro), AUDIO (the music folder; the game's own volumes are in
// DRIVER DETAILS), GAME (the interface, language and units, the modes, accessibility, starting and loading), EXTRAS (the
// port's gameplay and content additions, each off by default: extras, §7.46), SAVES (the
// game only) and MODS (the code mods' rows, then DEVELOPER MODS). Section ids are ids too (Menu keeps rows by id): new
// sections take 31 and up (30: LIGHTING, kept for the night branch).
static_assert(int(kRowHd) == int(kRowIdHdTextures) && int(kRowXboxTextures) == int(kRowIdXboxTextures), "page.h's row ids");

Row launcher_at_start_row(const Settings& s) {
    return toggle(kRowLauncherAtStart, "OPEN THE LAUNCHER AT START", s.launcher_at_start,
                  "On: starting the game shows the launcher first. Off: the launcher starts the game at once. "
                  "Hold Shift, or Back / Select on a controller, while it starts to open the launcher anyway. "
                  "Applies at the next start.");
}

Row portable_row(const Env::Portable& p, bool launcher) {
    const bool v = p.request >= 0 && !launcher ? p.request != 0 : p.on;
    Row r = toggle(kRowPortable, "PORTABLE MODE", v,
                   std::string("On: everything the port keeps for you (settings, saves, mods, logs, replays) is in a folder called "
                               "appdata beside the launcher, so the game can be carried on a USB stick. Off: in this computer's user folder. ") +
                       (launcher ? "The launcher moves your data now: it is copied and checked first, and the old folder is kept until the "
                                   "game has started from the new one."
                                 : "The launcher moves your data at its next start (it asks first)."));
    if (!p.disabled.empty()) {
        r.disabled = true;
        r.description += " " + p.disabled;
    }
    return r;
}

// chooserivals: RIVAL n PAINT -- Game and the paints SELECT CAR offers (1-6; eightcol: 1-8 with EIGHT COLOURS); a 7 or 8
// kept from EIGHT COLOURS shows as Game while it is off (b3r_rival_choice: the game's then)
static Row rival_paint_row(const Settings& s, int slot) {
    const int top = s.eight_colours ? 8 : 6;
    std::vector<std::string> values{"Game"};
    for (int p = 1; p <= top; ++p) values.push_back(std::to_string(p));
    const int v = s.rival_paint_of(slot);
    return choice(std::uint32_t(kRowRivalPaintFirst + slot - 1), "RIVAL " + std::to_string(slot) + " PAINT", values,
                  std::size_t(v >= 0 && v < top ? v + 1 : 0),
                  "The paint this rival's car races in, as the paints SELECT CAR offers. Game: the game's choice.");
}

// hdr (GitHub #44; include/b3gfx/hdr_map.h): DISPLAY > HDR. The switch always (disabled with its reason while the display
// has no HDR and it is Off); its three settings while it is On
constexpr int kHdrPaperMin = 80, kHdrPaperMax = 500, kHdrPaperStep = 20;
constexpr int kHdrPeaks[] = {0, 400, 600, 800, 1000, 1200, 1500, 2000, 3000, 4000};
static void hdr_rows(Tab& t, const Settings& s, const Env& env) {
    t.rows.push_back(section(54, "HDR"));
    std::string desc = "On: the picture in HDR on an HDR display (HDR turned on in the system's display settings). Colours, menus "
                       "and the HUD stay as without HDR, at PAPER WHITE; only the brightest parts the game draws (lamps, the sun, "
                       "sparks) go brighter. Screenshots and photos stay as they were. Drawn only.";
    if (s.hdr && env.hdr_output == 1) desc += " In use: HDR (scRGB).";
    else if (s.hdr && env.hdr_output == 2) desc += " In use: HDR10.";
    Row r = toggle(kRowHdr, "HDR", s.hdr, desc);
    if (env.hdr == 0) {
        r.description += " Needs an HDR display with HDR turned on in the system's display settings.";
        r.disabled = !s.hdr;   // (On stays changeable: back to Off)
    }
    t.rows.push_back(r);
    if (!s.hdr) return;
    const auto nits = [](int v) { return std::to_string(v) + " nits"; };
    {
        const std::size_t levels = std::size_t((kHdrPaperMax - kHdrPaperMin) / kHdrPaperStep + 2);   // Auto, 80 .. 500
        const int v = s.hdr_paper_white;
        const std::size_t at = v <= 0 ? 0 : std::size_t((std::clamp(v, kHdrPaperMin, kHdrPaperMax) - kHdrPaperMin + kHdrPaperStep / 2) / kHdrPaperStep + 1);
        const std::string text = v <= 0 ? (env.hdr_auto_paper > 0 ? "Auto (" + nits(env.hdr_auto_paper) + ")" : "Auto") : nits(std::clamp(v, kHdrPaperMin, kHdrPaperMax));
        t.rows.push_back(slider(kRowHdrPaperWhite, "PAPER WHITE", levels, at, text,
                                "How bright white is: the menus, the HUD and everything the game draws up to white. Auto: the "
                                "system's brightness for programs without HDR (Windows: SDR content brightness). Drawn only."));
    }
    {
        std::size_t at = 0;
        std::vector<std::string> names;
        for (std::size_t k = 0; k < std::size(kHdrPeaks); ++k) {
            names.push_back(kHdrPeaks[k] ? nits(kHdrPeaks[k]) : env.hdr_auto_peak > 0 ? "Auto (" + nits(env.hdr_auto_peak) + ")" : "Auto");
            if (kHdrPeaks[k] == s.hdr_peak) at = k;
        }
        if (s.hdr_peak > 0 && !at) {   // (a value written by hand: listed as itself)
            names.push_back(nits(s.hdr_peak));
            at = names.size() - 1;
        }
        t.rows.push_back(choice(kRowHdrPeak, "PEAK BRIGHTNESS", names, at,
                                "The brightest the highlights go: set it to your display's peak (its HDR calibration). Auto: what "
                                "the display reports. Drawn only."));
    }
    t.rows.push_back(choice(kRowHdrHighlights, "HIGHLIGHTS", {"Classic", "Enhanced"}, std::size_t(std::clamp(s.hdr_highlights, 0, 1)),
                            "Enhanced: the parts the game draws brighter than white (lamps, the sun, sparks) glow up to PEAK "
                            "BRIGHTNESS. Classic: they stop at white, as without HDR. Drawn only."));
}

Content build_content(const Settings& s, const Env& env) {
    Content c;
    {
        Tab t{"DISPLAY", {}};
        t.rows.push_back(section(1, "WINDOW"));
        t.rows.push_back(toggle(kRowFullscreen, "FULLSCREEN", s.fullscreen, "Borderless fullscreen on the window's display (F11 also switches it)."));
        t.rows.push_back(toggle(kRowVsync, "VSYNC", s.vsync, "Waits for the display before showing each frame."));
        {   // a limit the page does not offer (frame_cap = 90 written by hand) is listed as itself, not as Unlimited
            const std::vector<int> caps = frame_caps(s.frame_cap);
            std::vector<std::string> names;
            std::size_t at = 0;
            for (std::size_t k = 0; k < caps.size(); ++k) {
                names.push_back(caps[k] == kFrameCapAuto ? "Auto" : caps[k] ? std::to_string(caps[k]) : "Unlimited");
                if (caps[k] == s.frame_cap) at = k;
            }
            t.rows.push_back(choice(kRowFrameCap, "FRAME RATE LIMIT", names, at,
                                    "The most frames per second drawn. The game itself always runs at its own speed. "
                                    "Auto: 60 on a processor with 4 threads or fewer, so the game itself keeps up; no limit on others. "
                                    "Unlimited: no limit at all, for fast processors."));
        }
        t.rows.push_back(toggle(kRowBatterySaver, "BATTERY SAVER", s.battery_saver,
                                "On: while the PC runs on battery, the frame rate is held to 60 and the sparks and crash debris drawn at "
                                "most at Medium. Plugged in, nothing changes. Drawn only: the game is the same."));
        hdr_rows(t, s, env);   // hdr (GitHub #44)
        t.rows.push_back(section(31, "LAYOUT"));
        t.rows.push_back(choice(kRowHud, "RACE HUD LAYOUT", {"4:3", "Wide"}, s.hud_wide ? 1 : 0,
                                "Wide moves the race HUD to the window's edges. 4:3 keeps the PS2 layout."));
        t.rows.push_back(choice(kRowHudFilter, "HUD FILTER", {"Sharp", "Game"}, std::size_t(std::clamp(s.hud_filter, 0, 1)),
                                "Sharp keeps the HUD's text and icons crisp at any window size. Game scales them up smoothly, as the PS2 "
                                "does. Drawn only."));
        t.rows.push_back(choice(kRowFeLayout, "MENU LAYOUT", {"Edges", "4:3", "Panels"}, std::size_t(std::clamp(s.fe_layout, 0, 2)),
                                "The menus on a wide screen: panels to the edges, the PS2's 4:3 picture, or anchored to the edges."));
        t.rows.push_back(choice(kRowMovieFill, "MENU MOVIE SIDES", {"Black", "Blur"}, s.movie_fill ? 1 : 0,
                                "Beside the 4:3 menu movies on a wide screen: black, or a blurred copy of the movie."));
        // splitlayout1 (src/b3replay/splitlayout.h): the 2-player views
        t.rows.push_back(choice(kRowSplitLayout, "SPLIT SCREEN", {"Top / bottom", "Side by side"}, std::size_t(std::clamp(s.split_layout, 0, 1)),
                                "The two players' views in a 2-player race. Top / bottom is the game's own; side by side puts "
                                "them next to each other. Each view keeps its shape and its own HUD. Drawn only."));
        // hudmods (src/b3replay/hudmods.h; remaster-features §29): the race HUD's additions, drawn only, off by default
        t.rows.push_back(section(43, "RACE HUD"));
        t.rows.push_back(toggle(kRowRpmMeter, "RPM METER", s.rpm_meter,
                                "On: a thin bar of the engine revs under the speedometer, red near the rev limit. For the "
                                "automatic and the manual gearbox alike. Drawn only."));
        t.rows.push_back(toggle(kRowBoostShake, "BOOST BAR SHAKE", s.boost_shake,
                                "On: the boost bar shakes while you boost, as in the game's 2004 preview build. Drawn only."));
        t.rows.push_back(choice(kRowBoostMessages, "BOOST MESSAGES", {"Shown", "Hidden"}, std::size_t(std::clamp(s.boost_messages, 0, 1)),
                                "The messages over the boost bar (DRIFT, NEAR MISS, ONCOMING ...). Hidden keeps them out of "
                                "the view, with a raised camera for one. The boost you earn is the same. Drawn only."));
        t.rows.push_back(choice(kRowPopups, "POP-UPS", {"Shown", "Hidden"}, std::size_t(std::clamp(s.popups, 0, 1)),
                                "The big messages in the middle of the screen (TAKEDOWN!, NUDGE!, SLAM! ...), with their "
                                "score. Hidden keeps them out of the view. The boost you earn is the same. Drawn only."));
        t.rows.push_back(section(32, "CAMERA"));
        {
            const std::size_t levels = std::size_t((kFovMax - kFovMin) / kFovStep + 1);
            const int shown = s.fov > 0 ? s.fov : kGameFov;
            t.rows.push_back(slider(kRowFov, "FIELD OF VIEW", levels, fov_level(s.fov), shown == kGameFov ? "90 (GAME)" : std::to_string(shown),
                                    "How much of the road the race view shows, at full boost. The game's camera is unchanged."));
        }
        t.rows.push_back(toggle(kRowFovCorrection, "FOV CORRECTION", s.fov_correction,
                                "With a changed field of view, moves the view so the car keeps its size."));
        // 1.1: the chase camera further back / higher (drawn only; View::apply_fov)
        t.rows.push_back(choice(kRowCameraDistance, "CAMERA DISTANCE", {"-10%", "Game", "+10%", "+20%", "+30%", "+40%", "+50%"},
                                std::size_t(std::clamp(s.camera_distance, 90, 150) / 10 - 9),
                                "How far behind the car the chase camera sits. Game: the original camera. Drawn only."));
        t.rows.push_back(choice(kRowCameraHeight, "CAMERA HEIGHT", {"Game", "+0.25 m", "+0.5 m", "+0.75 m", "+1 m"},
                                std::size_t(std::clamp(s.camera_height, 0, 100) / 25),
                                "Raises the chase camera above the car; it tilts down to keep the car in view. Game: the original camera. Drawn only."));
        // orbitcam1 (src/b3replay/orbitcam.h): drawn only
        t.rows.push_back(toggle(kRowOrbitCamera, "ORBIT CAMERA", s.orbit_camera,
                                "On: in a race, the right stick turns the chase camera around your car to look left, right or behind; "
                                "it stops short of walls. A moment after you let go, the view eases back behind the car. "
                                "The mouse does it too, with the right button held. "
                                "On the PlayStation controller layout the right stick is the throttle and brake, so it stays the game's there. "
                                "The game is unchanged."));
        {   // orbitcam2: LOOK (the stick points the view, as in Burnout Revenge) or SWING (orbitcam1's: the stick turns it)
            Row r = choice(kRowOrbitStyle, "ORBIT STYLE", {"Look", "Swing"}, std::size_t(std::clamp(s.orbit_style, 0, 1)),
                           "Look: the view turns to where you point the stick (down looks behind), as in Burnout Revenge. "
                           "Swing: the stick turns the view round while you hold it, and up or down raises or lowers it. Drawn only.");
            r.disabled = !s.orbit_camera;
            t.rows.push_back(std::move(r));
        }
        {   // gh36 (issue #36): how the view comes back when the stick is let go
            Row r = choice(kRowOrbitReturn, "ORBIT RETURN", {"Eased", "Quick", "Instant"}, std::size_t(std::clamp(s.orbit_return, 0, 2)),
                           "Eased: the view stays a moment after you let go of the stick, then eases back behind the car. "
                           "Quick: it swings straight back. Instant: it is behind the car at once. Drawn only.");
            r.disabled = !s.orbit_camera;
            t.rows.push_back(std::move(r));
        }
        // camroll1 (src/b3replay/orbitcam.h ChaseRoll): drawn only
        t.rows.push_back(choice(kRowCameraRoll, "CAMERA ROLL", {"Off", "Subtle", "Strong"}, std::size_t(std::clamp(s.camera_roll, 0, 2)),
                                "In a race, the chase camera leans into corners. "
                                "Subtle: up to 4 degrees. Strong: up to 8 degrees. "
                                "The game is unchanged."));
        // finishcam1 (src/b3replay/finishcam.h): drawn only
        t.rows.push_back(choice(kRowFinishCamera, "FINISH CAMERA", {"Game", "Set pieces"}, std::size_t(std::clamp(s.finish_camera, 0, 1)),
                                "After you cross the finish line, the camera cycles through 12 set pieces of angles around your car, "
                                "5 seconds each, from the game's own data. With DRAW DISTANCE PS2 they stay around the finish line. "
                                "Game: the game's finish shot. "
                                "The game is unchanged."));
        // (takedowncam: TAKEDOWN CAMERA, row 462, held back for a later update: not shown; takedowncam.h)
        // options3 (src/b3replay/crashhold.h: drawn only)
        t.rows.push_back(toggle(kRowCrashCamera, "CRASH CAMERA", s.crash_camera,
                                "On: when you crash, the game cuts to its crash camera, as the original. Off: the view stays behind "
                                "your car. The takedown camera is the game's own option (DRIVER DETAILS > SETTINGS). Camera only."));
        // incar: the bumper view (the camera button's) drawn from just above the bonnet; its rear-view mirror
        t.rows.push_back(toggle(kRowBonnetCamera, "BONNET CAMERA", s.bonnet_camera,
                                "On: the game's bumper view (the camera button) becomes a bonnet view, from just above your car's bonnet. Drawn only."));
        t.rows.push_back(choice(kRowRearMirror, "REAR-VIEW MIRROR", {"Off", "Bonnet camera", "All views"},
                                std::size_t(std::clamp(s.rear_mirror, 0, 2)),
                                "Bonnet camera: with the bonnet camera, a mirror at the top of the picture shows the road behind you. "
                                "All views: in the chase and bumper views too. "
                                "Not in split screen, replays, photo mode or the look-back view."));
        // replaycams (src/b3replay/replaycams.h: drawn only)
        t.rows.push_back(choice(kRowReplayCameraCuts, "REPLAY CAMERA CUTS", {"Game", "Stay"}, s.replay_camera_stay ? 1 : 0,
                                "Game: in a race replay, a crash cuts to the game's crash camera, whatever camera you chose. "
                                "Stay: the camera you chose stays on. Camera only."));
        // the frame pacing rows together, last: most players leave them on Auto
        t.rows.push_back(section(3, "SMOOTHNESS"));
        t.rows.push_back(toggle(kRowInterp, "FRAME INTERPOLATION", s.interpolation,
                                "Smooth frames between the game's own. Off shows its 60 / 30 steps as on the PS2."));
        t.rows.push_back(choice(kRowLatency, "LATENCY MODE", {"Auto", "Low", "Smooth", "Newest"}, std::size_t(std::clamp(s.latency, 0, 3)),
                                std::string("Low: least input delay. Smooth: steadiest motion. Newest: no blending.") + kRestart));
        t.rows.push_back(choice(kRowLead, "PREDICTION", {"Auto", "0%", "25%", "50%", "75%", "100%"}, s.lead < 0 ? 0 : std::size_t(std::clamp(s.lead, 0, 100) / 25 + 1),
                                std::string("How far Low mode looks past the newest game tick.") + kRestart));
        t.rows.push_back(choice(kRowFlight, "FRAMES IN FLIGHT", {"Auto", "1", "2", "3"}, s.frames_in_flight < 1 ? 0 : std::size_t(std::min(s.frames_in_flight, 3)),
                                std::string("Frames the GPU may queue: 1 is the most direct, more can be smoother. "
                                            "Auto: 1, or 2 while the graphics card holds the frame rate below its target (with LATENCY MODE Auto).") + kRestart));
        c.tabs.push_back(std::move(t));
    }
    {
        Tab t{"GRAPHICS", {}};
        {   // the first row of the tab it changes (and EFFECTS)
            std::vector<std::string> presets;
            for (Preset p : kPresets) presets.push_back(preset_name(p));
            t.rows.push_back(choice(kRowPreset, "QUALITY PRESET", presets, index_of(kPresets, matching_preset(s)),
                                    "Sets every quality and effects row at once. HIGH is the default."));
        }
        std::vector<std::string> msaa;
        for (int m : kMsaa) msaa.push_back(m == 1 ? "Off" : "MSAA " + std::to_string(m) + "x");
        t.rows.push_back(section(10, "IMAGE"));
        t.rows.push_back(choice(kRowMsaa, "ANTI-ALIASING", msaa, index_of(kMsaa, s.msaa),
                                std::string("Smooths jagged edges.") + kRestart +
                                    (env.old_driver_year.empty() ? std::string()   // olddriver: an old NVIDIA / AMD / Intel driver (the launcher)
                                                                 : " Your graphics driver is from " + env.old_driver_year +
                                                                       ": if cars look see-through with anti-aliasing on, update it from " +
                                                                       (env.old_driver_site.empty() ? std::string("nvidia.com/drivers") : env.old_driver_site) + ".")));
        t.rows.push_back(choice(kRowFilter, "TEXTURE FILTERING",
                                {"Point", "Bilinear (PS2)", "Trilinear", "Anisotropic 2x", "Anisotropic 4x", "Anisotropic 8x", "Anisotropic 16x"},
                                std::size_t(s.filter), std::string("Sharpness of textures at an angle.") + kRestart));
        t.rows.push_back(choice(kRowPs2TextureLod, "DISTANT TEXTURES", {"PC", "PS2"}, s.ps2_texture_lod ? 1 : 0,
                                "PS2: the track's textures soften with distance as on the PS2, at the same distances whatever the "
                                "resolution. PC: as sharp as the screen allows."));
        {   // effects2: the 3D picture at a share of the window (a weak GPU / handheld); the HUD and menus stay sharp
            std::vector<std::string> scales;
            for (int pct : kRenderScales) scales.push_back(std::to_string(pct) + "%");
            t.rows.push_back(choice(kRowRenderScale, "RENDER SCALE", scales, render_scale_index(s.render_scale),
                                    "How large the 3D picture is drawn, as a share of the window, then scaled up. Lower is faster on a weak "
                                    "graphics chip; the HUD and menus stay sharp. 100% is the normal picture. "
                                    "Above 100%, it is drawn larger and scaled down: smoother edges and finer detail, for a large cost. "
                                    "150% and 200% want a graphics card with plenty of memory."));
            t.rows.push_back(choice(kRowUpscaling, "UPSCALING", {"Bilinear", "Sharp"}, std::size_t(std::clamp(s.upscaling, 0, 1)),
                                    "How a RENDER SCALE below 100% is brought up to the window. Sharp: a sharper picture with "
                                    "clean edges, for a small cost. Bilinear: softer, the cheapest."));
        }
        t.rows.push_back(toggle(kRowDither, "DITHER", s.dither, "A fine pattern that hides the steps in smooth gradients such as the sky."));
        t.rows.push_back(choice(kRowPs2Output, "OUTPUT", {"PC", "PS2"}, s.ps2_output ? 1 : 0,
                                "PS2: the picture as the PS2 sent it to the TV, in 15-bit colour with the game's own fine pattern, "
                                "which changes every frame. PC: full colour."));
        if (env.graphics_api)   // d3d12 (Windows)
            t.rows.push_back(choice(kRowGraphicsApi, "GRAPHICS API", {"Auto", "Vulkan", "D3D12"}, std::size_t(std::clamp(s.graphics_api, 0, 2)),
                                    std::string("The graphics interface the game draws with. Auto uses Vulkan, and Direct3D 12 when no working "
                                                "Vulkan device can be created. Try D3D12 if the picture shows faults with your graphics card.") + kRestart));
        t.rows.push_back(section(33, "TEXTURES"));
        // hdoff (2026-12-20: a player's mod "just didn't load" -- the folder was set, the switch Off): said in
        // the rows themselves
        const bool hd_off_set = !s.hd_textures && !s.hd_pack_dir.empty();
        const std::string hd_off_note = hd_off_set ? "A pack folder is set but HD TEXTURES is Off: turn it on to use the pack. " : "";
        // (readfix N14: also while a folder is chosen -- Off, no pack is loaded, and the row would be gone with the notes
        // that say to turn it on here)
        if (env.hd_pack || env.xbox_textures || !s.hd_pack_dir.empty())
            t.rows.push_back(toggle(kRowHd, "HD TEXTURES", s.hd_textures, hd_off_note + "The HD texture pack given at start (applies when the game next starts). "
                                    "F4 switches the HD textures on and off at once while you play, to compare."));   // hdkey
        if (env.xbox_textures)   // xboximport; settingsui: beside the HD switch and the pack
            t.rows.push_back(toggle(kRowXboxTextures, "XBOX TEXTURES", s.xbox_textures,
                                    "The textures imported from your Xbox disc in the launcher, below your own HD pack and the mods' packs. "
                                    "It is a small improvement: some building fronts, signs and car paint are somewhat sharper. "
                                    "Used while HD TEXTURES is on. Applies at the next start."));
        if (env.hd_pack || env.launcher)   // texpack: how a pack's PNG / BC7 files are kept (with a pack, and in the launcher)
            t.rows.push_back(choice(kRowHdMemory, "HD TEXTURE MEMORY", {"Auto", "Full quality", "Compressed"},
                                    std::size_t(std::clamp(s.hd_texture_memory, 0, 2)),
                                    "How an HD texture pack's PNG and BC7 files are kept on the graphics card. "
                                    "Full quality: as the files are, as PCSX2 keeps them; they take about four times the memory. "
                                    "Compressed: packed when they load, a quarter of the memory, a little less sharp. "
                                    "Auto: full quality on a graphics card with 6 GB of its own memory or more, compressed otherwise. "
                                    "Applies at the next start."));
        if (env.launcher) {   // the launcher's HD Textures page chooses, downloads and removes the pack
            Row page = note(kActionOpenHdPage, "HD TEXTURE PACK", "HD Textures",
                            "The launcher's HD Textures page: choose the pack's folder, get the pack, or stop using it.");
            page.disabled = false;
            t.rows.push_back(page);
        } else {   // mac5: the HD pack's folder (remaster-features §8)
            std::string name = "None";
            if (!s.hd_pack_dir.empty()) {
                std::string d = s.hd_pack_dir;
                while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
                const std::size_t cut = d.find_last_of("/\\");
                name = cut == std::string::npos ? d : d.substr(cut + 1);
            }
            std::string desc = "A PCSX2 texture replacement folder for this game (its SLUS-21050 folder, or the folder above it). "
                               "Only its replacements are read: PCSX2's dumps are left out. Applies at the next start.";   // pcsx2mods
            if (!s.hd_pack_dir.empty()) desc += std::string(" Chosen: ") + s.hd_pack_dir + (env.hd_pack_loaded ? " (in use)." : " (not in use yet).");
            if (!s.hd_pack_dir.empty() && !s.hd_textures) desc += " A pack folder is set but HD TEXTURES is Off: turn it on to use the pack.";   // hdoff
            if (!env.hd_pack_status.empty()) desc += " " + env.hd_pack_status;
            Row pick = note(kActionChooseHdPack, "HD TEXTURE PACK", name, desc);
            pick.disabled = false;
            t.rows.push_back(pick);
            if (!s.hd_pack_dir.empty()) {
                Row none = note(kActionClearHdPack, "REMOVE HD PACK", "Remove", "Stop using the chosen folder from the next start (the files stay).");
                none.disabled = false;
                t.rows.push_back(none);
            }
        }
        t.rows.push_back(section(11, "WORLD"));
        t.rows.push_back(choice(kRowWholeTrack, "DRAW DISTANCE", {"PS2", "Whole track"}, s.whole_track ? 1 : 0,
                                "Whole track: every part of the course drawn, no pop-in in the distance. PS2: the original's streamed set."));
        t.rows.push_back(choice(kRowTrafficDistance, "TRAFFIC DISTANCE", {"Game", "Far"}, std::size_t(std::clamp(s.traffic_distance, 0, 1)),
                                "Far: the traffic further down the road is drawn too, out to about 500 m, instead of appearing at 275 m. "
                                "The picture only."));
        t.rows.push_back(toggle(kRowShadows, "CAR SHADOWS", s.shadows, "The shadows under the cars."));
        t.rows.push_back(toggle(kRowSkids, "SKID MARKS", s.skid_marks, "Tyre marks on the road."));
        t.rows.push_back(toggle(kRowSpecular, "ROAD SHINE", s.specular, "The road's specular highlight pass."));
        t.rows.push_back(choice(kRowRoadReflections, "ROAD REFLECTIONS", {"Off", "Low", "High"},
                                std::size_t(std::clamp(s.road_reflections, 0, 2)),
                                "The road mirrors the cars, signs and lights around it: faintly when dry, strongly in the rain. "
                                "At night the lights draw long streaks on the road. "
                                "Low: a softer reflection for slower graphics cards. Drawn only."));
        t.rows.push_back(toggle(kRowSun, "SUN AND LENS FLARE", s.sun, "The sun's glow and its lens flare."));
        t.rows.push_back(toggle(kRowCoronas, "CAR AND TRAFFIC LIGHTS", s.coronas, "The glow of head, tail and traffic lights and the boost flame."));
        // night (remaster-features §17 / §18): GRAPHICS' last section, after WORLD
        t.rows.push_back(section(30, "LIGHTING"));
        // TIME OF DAY and MOON (rows 370-371): night mode is held back in 1.3.0, still being finished (street lamps,
        // billboard lights, covered roads); it returns in an update
        t.rows.push_back(toggle(kRowSurfaceDetail, "SURFACE DETAIL", s.surface_detail,
                                "Relief and sheen on the road, kerbs and walls from their textures, lit by the sun or the moon. Drawn only."));
        if (s.extra_night)   // extras: NIGHT on: the moon of its night races
            t.rows.push_back(toggle(kRowMoon, "MOON", s.moon,
                                    "The moon in the night sky, and its cool light on the cars, the road and the walls facing it. "
                                    "It lights the road's relief too, a small extra cost even with SURFACE DETAIL off."));
        if (s.extra_night)   // arrowglow (remaster-features §35.6): the road-closure boards at night
            t.rows.push_back(choice(kRowRoadArrows, "ROAD ARROWS AT NIGHT", {"As by day", "Glow"}, s.road_arrows != 0 ? 1 : 0,
                                    "Glow: the flashing arrow and cross boards that close off lanes light up at night in their bulbs' colour, "
                                    "the lit bulbs bright. As by day: they stay as dark as the road around them until headlights reach them. "
                                    "Drawn only."));
        if (s.extra_night)   // windowtint (remaster-features §35.10): the lit windows' colour at night
            t.rows.push_back(choice(kRowWindowLight, "WINDOW LIGHT COLOUR", {"As set", "Warm", "Neutral", "Cool", "Mixed"},
                                    std::size_t(std::clamp(s.window_light, 0, 4)),
                                    "The colour of lit windows at night. As set: each building's own, as the night lights give it. "
                                    "Warm, Neutral or Cool: every lit window that colour. Mixed: each building one of the three. Drawn only."));
        // AMBIENT OCCLUSION (row 373) is held back in 1.3.0: it draws noise lines over the picture; it returns fixed in an update
        t.rows.push_back(toggle(kRowSunShadows, "SUN SHADOWS", s.sun_shadows,
                                "Real shadows of the cars on the road, cast by the sun or, at night, the moon. "
                                "None in tunnels and under bridges. Sharper with ANTI-ALIASING at 4x or more. Drawn only."));
        t.rows.push_back(toggle(kRowPropShadows, "PROP SHADOWS", s.prop_shadows,
                                "With SUN SHADOWS: the lamp posts, signs, barriers and other roadside props cast shadows too. Drawn only."));
        if (s.extra_night)   // nightshadow (remaster-features §51): the street lamps' shadows at night
            t.rows.push_back(choice(kRowLampShadows, "LAMP SHADOWS", {"Off", "Low", "High"}, std::size_t(std::clamp(s.lamp_shadows, 0, 2)),
                                    "At night the cars cast shadows in the pools of the street lamps above them, your own car first. "
                                    "With PROP SHADOWS the lamp posts and signs too. "
                                    "Low: fewer lamps and softer shadows for slower graphics cards. Drawn only."));
        if (s.extra_night)   // headbeam (remaster-features §53): the headlights' beam shape at night
            t.rows.push_back(choice(kRowHeadlightBeams, "HEADLIGHT BEAMS", {"Classic", "Shaped"}, std::size_t(std::clamp(s.headlight_beams, 0, 1)),
                                    "Shaped: the headlights light the road as real low beams do, a wide fan with a bright spot far ahead and a soft "
                                    "edge above, reaching further at speed. Classic: a round pool ahead of the car. Drawn only."));
        if (s.extra_night)   // lamphaze (remaster-features §54): the air's glow round the street lamps at night
            t.rows.push_back(choice(kRowLampHaze, "LAMP HAZE", {"Off", "Low", "High"}, std::size_t(std::clamp(s.lamp_haze, 0, 2)),
                                    "At night the air glows softly round the street lamps, with cones of light under them in the rain. "
                                    "Low: the nearest lamps only, for slower graphics cards. Drawn only."));
        // xboxglow: Xbox (remaster-features §35.5; its Xbox all lamps value was withdrawn)
        t.rows.push_back(choice(kRowTunnelLights, "TUNNEL LIGHTS", {"Game", "Glow", "Xbox"},
                                std::size_t(std::clamp(s.tunnel_lights, 0, 2)),
                                "Glow: the light fittings in tunnels and underpasses glow, with small halos. "
                                "Xbox: their lit parts glow through the bloom, as on the Xbox. Game: the original look. Drawn only."));
        // WEATHER (row 650: Dry / Rain, "Rain: falling rain, wet roads that mirror the lights, spray from the wheels and a
        // grey sky. Dry: the game's own weather. Drawn only.") is held back with night mode until it is released
        c.tabs.push_back(std::move(t));
    }
    {
        Tab t{"EFFECTS", {}};
        t.rows.push_back(section(20, "POST"));
        t.rows.push_back(toggle(kRowBlur, "MOTION BLUR", s.motion_blur, "The game's speed blur."));
        t.rows.push_back(slider(kRowRadial, "BOOST BLUR", 11, std::size_t(std::clamp(s.radial_blur, 0, 100) / 10),
                                std::to_string(std::clamp(s.radial_blur, 0, 100) / 10 * 10) + "%", "The radial blur while boosting. 50% is the default."));
        t.rows.push_back(choice(kRowBloomLevel, "BLOOM", {"Off", "Soft", "Standard"}, s.bloom ? std::size_t(std::clamp(s.bloom_level, 1, 2)) : 0,
                                "The glow around bright lights. Soft: a gentle glow that keeps the detail of signs and sky. Standard: the game's own, strong glow."));
        t.rows.push_back(choice(kRowPost, "POST QUALITY", {"PS2", "PC"}, s.post_pc ? 1 : 0,
                                "PC draws blur and bloom at the window's resolution; PS2 at the console's buffer sizes."));
        t.rows.push_back(section(21, "CRASHES"));
        // effects2: Off / Low / Medium / High; High is the game's whole set, Low and Medium draw a share of the particles
        const std::vector<std::string> levels = {"Off", "Low", "Medium", "High"};
        t.rows.push_back(choice(kRowSparks, "SPARKS", levels, std::size_t(std::clamp(s.sparks, 0, 3)),
                                "Sparks from scrapes and crashes. High: all of them. Medium: half. Low: a quarter, still bright. A weaker PC "
                                "draws crashes faster with less. Drawn only: the crash is the same."));
        t.rows.push_back(toggle(kRowScrapes, "SCRAPES", s.scrapes, "The scrape streaks along walls and cars (drawn only)."));
        t.rows.push_back(choice(kRowPopcorn, "CRASH DEBRIS", levels, std::size_t(std::clamp(s.popcorn, 0, 3)),
                                "The small bits of a crash. High: all of them. Medium: half. Low: a quarter. Drawn only: the crash is the same."));
        t.rows.push_back(toggle(kRowExtraParticles, "EXTRA PARTICLES", s.extra_particles,
                                "More sparks, debris, smoke, dust and glass in crashes and scrapes, and a fireball when a car is wrecked, in "
                                "every mode. Drawn only: the crash is the same. Costs some speed in big crashes."));
        t.rows.push_back(toggle(kRowDamage, "DAMAGE", s.damage, "Bent bodywork. Off draws undamaged cars; the crash itself is unchanged."));
        t.rows.push_back(toggle(kRowGlass, "GLASS DAMAGE", s.glass_damage, "Cracked and broken glass. Off draws intact glass."));
        c.tabs.push_back(std::move(t));
    }
    {
        Tab t{"CAR", {}};
        // carpaint (remaster-features §15): player 1's car, drawn only
        t.rows.push_back(section(19, "CAR PAINT"));
        t.rows.push_back(choice(kRowCarPaint, "CAR PAINT", {"Game", "Custom"}, s.car_paint == 1 ? 1 : 0,
                                "Custom: your car in your own colour (the three rows below) instead of the paint picked in the car select. "
                                "Cars with one fixed livery keep it. Drawn only: the game, replays and saves keep the car select's paint. "
                                "Changing the colour on SELECT CAR sets it back to Game."));   // paintsel
        // padpaint: the colour rows with a swatch of the colour they make; player 2's the same below. settingsui: a row of
        // ready colours above them (it sets the three and turns the custom paint on)
        const auto colour_rows = [&t](std::uint32_t preset_id, const char* preset_label, const std::uint32_t ids[3], const char* const names[3],
                                      const int vals[3], bool custom) {
            std::int32_t rgb = 0;
            for (int k = 0; k < 3; ++k) rgb = rgb << 8 | std::clamp(vals[k], 0, 255);
            Row p = choice(preset_id, preset_label, paint_preset_names(vals), paint_preset_index(vals),
                           "A ready colour: sets the three rows below and turns the custom paint on. Custom: the colour of the rows below.");
            p.swatch = rgb;
            t.rows.push_back(p);
            for (int k = 0; k < 3; ++k) {
                const int v = std::clamp(vals[k], 0, 255);
                Row r = slider(ids[k], names[k], kPaintLevels, std::size_t((v + kPaintStep / 2) / kPaintStep), std::to_string(v),
                               "The custom paint's colour, 0 to 255 for each of red, green and blue.");
                r.disabled = !custom;
                r.swatch = rgb;
                t.rows.push_back(r);
            }
        };
        {
            const char* const names[3] = {"PAINT RED", "PAINT GREEN", "PAINT BLUE"};
            const std::uint32_t ids[3] = {kRowPaintRed, kRowPaintGreen, kRowPaintBlue};
            const int vals[3] = {s.paint_red, s.paint_green, s.paint_blue};
            colour_rows(kRowPaintPreset, "COLOUR", ids, names, vals, s.car_paint == 1);
        }
        t.rows.push_back(choice(kRowPaintFinish, "FINISH", {"Gloss", "Metallic", "Pearl", "Chrome"}, std::size_t(std::clamp(s.paint_finish, 0, 3)),
                                "The paint's finish on both players' cars. Gloss: the game's. Metallic: a stronger reflection in the "
                                "paint's colour, with a sparkle of flakes in the light. Pearl: the colour shifts as the car turns to the "
                                "light. Chrome: a mirror finish that shows the world around the car, tinted by the paint's colour. "
                                "Drawn only."));
        t.rows.push_back(toggle(kRowDecals, "DECALS", s.car_decals,
                                "Off: your car without its logos, numbers and stripes, in plain paint; lights, grilles and wheels stay. Drawn only."));
        // paint2: the other layers' colours (any colour: the paint panel's COLOUR PICKER on SELECT CAR)
        const auto layer_rows = [&](int player) {
            static const char* const labels[2][3] = {{"DECAL COLOUR", "WHEEL COLOUR", "BOOST GLOW COLOUR"},
                                                      {"P2 DECAL COLOUR", "P2 WHEEL COLOUR", "P2 BOOST GLOW COLOUR"}};
            static const char* const desc[3] = {
                "The colour of the logos, numbers and stripes. Game: their own colours. Any colour: the paint panel on SELECT CAR. Drawn only.",
                "The colour of the wheels' rims (the tyres stay dark). Game: their own. Any colour: the paint panel on SELECT CAR. Drawn only.",
                "The colour of the exhaust's glow while boosting. Game: the game's. Any colour: the paint panel on SELECT CAR. Drawn only."};
            for (int l = 1; l < kPaintLayers; ++l)
                t.rows.push_back(layer_colour_row(s, player, l, kRowLayerColour + 4u * std::uint32_t(player) + std::uint32_t(l),
                                                  labels[player][l - 1], desc[l - 1]));
        };
        layer_rows(0);
        t.rows.push_back(section(23, "PLAYER 2 CAR PAINT"));
        t.rows.push_back(choice(kRowP2Paint, "P2 CAR PAINT", {"Game", "Custom"}, s.p2_car_paint == 1 ? 1 : 0,
                                "Player 2's car in the split screen: Custom draws it in the colour of the three rows below instead "
                                "of the paint picked in the car select. Drawn only. Changing the colour on SELECT CAR sets it back to Game."));   // paintsel
        {
            const char* const names[3] = {"P2 PAINT RED", "P2 PAINT GREEN", "P2 PAINT BLUE"};
            const std::uint32_t ids[3] = {kRowP2Red, kRowP2Green, kRowP2Blue};
            const int vals[3] = {s.p2_paint_red, s.p2_paint_green, s.p2_paint_blue};
            colour_rows(kRowP2PaintPreset, "P2 COLOUR", ids, names, vals, s.p2_car_paint == 1);
        }
        t.rows.push_back(toggle(kRowP2Decals, "P2 DECALS", s.p2_car_decals,
                                "Off: player 2's car without its logos, numbers and stripes, in plain paint. Drawn only."));
        layer_rows(1);   // paint2
        t.rows.push_back(section(52, "RIVALS"));   // gh35 (src/b3replay/rivalpaint.h)
        t.rows.push_back(choice(kRowRivalPaint, "RIVAL PAINT", {"Game", "Schemes", "Per car"}, std::size_t(std::clamp(s.rival_paint, 0, 2)),
                                "Schemes: the other racers' cars in liveries from a list of colour schemes, a different one for each. "
                                "On a track they get the same schemes every time. Per car: each car always wears its own livery, "
                                "wherever it races, so you know it again. Game: the paint the game gives them. Drawn only."));
        t.rows.push_back(choice(kRowRivalExtraPaints, "RIVAL EXTRA PAINTS", {"All cars", "Modded cars", "Off"},   // rivalpaints
                                std::size_t(std::clamp(s.rival_extra_paints, 0, 2)),
                                "The game gives the other racers only the first 3 paints of their car. All cars: any paint you "
                                "could pick for that car on SELECT CAR. Modded cars: only for cars from mods and your own cars. "
                                "Drawn only."));
        t.rows.push_back(toggle(kRowEightColours, "EIGHT COLOURS", s.eight_colours != 0,   // eightcol
                                "On: each car's paints 7 and 8, the team liveries the game keeps for online team races, join "
                                "the choice. With RIVAL EXTRA PAINTS, the other racers are drawn in any of their car's eight "
                                "paints, a new pick every race. On SELECT CAR, Color goes on past 6 to 7 and 8. Drawn only. Others in an "
                                "online race see the game's colour."));
        t.rows.push_back(toggle(kRowNemesis, "NEMESIS", s.nemesis,
                                "The rival car that takes you down most becomes your nemesis: in its own black and red livery, "
                                "labelled NEMESIS, announced when a race starts. Take it down three times to dethrone it. Counted for "
                                "each profile of each save file. Your races and records are not changed."));
        if (s.extra_rivals_cars && !env.car_names.empty()) {   // chooserivals: RIVALS' CARS Chosen's cars (SELECT OPTIONS)
            const std::vector<int> allowed = rival_cars_listed(env);
            for (int slot = 1; slot <= kChosenRivalSlots; ++slot) {
                std::vector<std::string> values{"Random"};
                std::size_t at = 0;
                for (std::size_t k = 0; k < allowed.size(); ++k) {
                    values.push_back(env.car_names[std::size_t(allowed[k])]);
                    if (allowed[k] == s.rival_car_of(slot)) at = k + 1;
                }
                t.rows.push_back(choice(std::uint32_t(kRowRivalCarFirst + slot - 1), "RIVAL " + std::to_string(slot), values, at,
                                        env.car_unlocked.empty()
                                            ? "RIVALS' CARS Chosen (SELECT OPTIONS): this rival's car. Random: the game's pick. Unlocked cars only, checked at the race. Rivals 6 and 7 (MORE RIVALS): the game's pick."
                                            : "RIVALS' CARS Chosen (SELECT OPTIONS): this rival's car. Random: the game's pick. Only the cars you have unlocked. Rivals 6 and 7 (MORE RIVALS): the game's pick."));
                t.rows.push_back(rival_paint_row(s, slot));
            }
        } else if (s.world_tour_rival_colours == 1) {   // wtcolours: Chosen's paints without RIVALS' CARS' car rows
            for (int slot = 1; slot <= kChosenRivalSlots; ++slot) t.rows.push_back(rival_paint_row(s, slot));
        }
        t.rows.push_back(section(34, "CAR LOOK"));
        t.rows.push_back(choice(kRowCarDetail, "CAR DETAIL", {"Game", "Highest"}, s.car_detail_highest ? 1 : 0,
                                "Highest draws every car at full detail at any distance."));
        t.rows.push_back(choice(kRowCarReflect, "CAR REFLECTIONS", {"Off", "Original", "Enhanced"}, std::size_t(std::clamp(s.car_reflections, 0, 2)),
                                "Enhanced: glossy sky and sun reflections on the paint and glass. Original: the game's own. Off: none."));
        // reflect2 (docs/car-shading.md §10): the env map's track part, drawn only
        t.rows.push_back(choice(kRowReflectDistance, "REFLECTION DISTANCE", {"Game", "200 m", "300 m"}, std::size_t(std::clamp(s.reflect_distance, 0, 2)),
                                "How far the cars' reflections reach. Game: 100 m, as the original. "
                                "Further shows more of the track in the paint and costs more."));
        t.rows.push_back(choice(kRowReflectDetail, "REFLECTION DETAIL", {"Track", "Track and props", "Track, props and cars"},
                                std::size_t(std::clamp(s.reflect_detail, 0, 2)),
                                "Track and props: the barriers, signs, cones and lamp posts near the car show in its reflections too. "
                                "Track, props and cars: the other cars nearby as well."));
        t.rows.push_back(choice(kRowReflectUpdate, "REFLECTION UPDATE", {"Every frame", "Every 2nd frame"}, std::size_t(std::clamp(s.reflect_update, 0, 1)),
                                "Every 2nd frame: the reflections are redrawn half as often, for slower graphics cards."));
        t.rows.push_back(choice(kRowReflectResolution, "REFLECTION RESOLUTION", {"Standard", "High"}, std::size_t(std::clamp(s.reflect_resolution, 0, 1)),
                                "High: sharper reflections, drawn at twice the size. Standard: as the original."));
        t.rows.push_back(choice(kRowPs2ReflectionMap, "REFLECTION MAP", {"PC", "PS2"}, s.ps2_reflection_map ? 1 : 0,
                                "PS2: the reflections of the game's own pass are taken from a small round map, as on the PS2: "
                                "softer and smoother over the body. PC: sharp."));
        // blinkers1 (tools/native/turn_signals.h): the racers' lights only
        t.rows.push_back(choice(kRowTurnSignals, "TURN SIGNALS", {"Off", "On"}, std::size_t(std::clamp(s.turn_signals, 0, 1)),
                                "On: the other racers' indicators blink before a bend, on every track. "
                                "Their lights only: the race is unchanged."));
        // gh37 (src/b3replay/lampdamage.h): drawn only
        t.rows.push_back(choice(kRowHeadlightDamage, "HEADLIGHT DAMAGE", {"Off", "On"}, std::size_t(std::clamp(s.headlight_damage, 0, 1)),
                                "On: your headlights flicker, then go out one by one, as your car's health falls. "
                                "The game keeps a health in Road Rage (and in races a mod gives Road Rage's damage); elsewhere they stay whole. "
                                "Drawn only."));
        t.rows.push_back(section(35, "GARAGE"));
        // garagecam1 (src/b3replay/garagecam.h): drawn only
        t.rows.push_back(toggle(kRowGarageCamera, "GARAGE CAMERA", s.garage_camera,
                                "On: on the car pages (car select, your garage), the right stick or a mouse drag on the car "
                                "turns the view around the car; a second after you let go, the car spins on its own again. "
                                "The game is unchanged."));
        // carsel1 (src/native/input_keys.h ShoulderSeries): on by default, input-changing
        t.rows.push_back(choice(kRowSeriesShoulders, "CAR SERIES ON L1 / R1", {"Off", "On"}, std::size_t(std::clamp(s.series_shoulders, 0, 1)),
                                "On: in the car select, the shoulder buttons (L1 / R1, LB / RB, or their keys) change the car "
                                "series as Left / Right do, and show beside the series arrows. On by default. Changes the input "
                                "the game gets; Off is the original."));
        // carstats1 (tools/native/car_stats.h): the car select page only
        t.rows.push_back(choice(kRowCarStats, "CAR STATS", {"Game", "More"}, std::size_t(std::clamp(s.car_stats, 0, 1)),
                                "More: the car select page also shows GRIP and ACCELERATION, worked out from each car's handling. "
                                "Game: TOP SPEED and WEIGHT only."));
        c.tabs.push_back(std::move(t));
    }
    {
        Tab t{"CONTROLS", {}};
        // rumble1 (controller rumble, src/native/pad_actuator.h)
        t.rows.push_back(section(16, "FEEDBACK"));
        t.rows.push_back(choice(kRowRumble, "RUMBLE", {"Off", "On"}, std::size_t(std::clamp(s.rumble, 0, 1)),
                                "On: the game's own rumble on your controllers (player 1's and player 2's), as on the PS2's "
                                "DualShock 2. The game's VIBRATION option (Driver Details) still applies. Off is the original port."));
        {
            const int pct = std::clamp(s.rumble_strength, 10, 100) / 10 * 10;
            t.rows.push_back(slider(kRowRumbleStrength, "RUMBLE STRENGTH", 10, std::size_t(pct / 10 - 1), std::to_string(pct) + "%",
                                    "How strongly the controllers rumble. 100% is the full motor speed the game asks for."));
        }
        // issue #16: on Windows it also picks SDL's controller path; a change opens the controllers again at once
        // (b3port/trigger_rumble.h, nativepad.cpp set_trigger_path)
        t.rows.push_back(toggle(kRowRumbleTriggers, "TRIGGER RUMBLE", s.rumble_triggers,
                                "Also the triggers' own motors, on controllers that have them (Xbox One and Series)."));
        // pad1 (src/native/pad_triggers.h): DualSense adaptive triggers, drawn from the game's state (nothing sent to the game)
        t.rows.push_back(choice(kRowAdaptiveTriggers, "ADAPTIVE TRIGGERS", {"Off", "On"}, std::size_t(std::clamp(s.adaptive_triggers, 0, 1)),
                                "On: a DualSense's triggers push back while you drive: the brake firmly, the accelerator lightly, "
                                "buzzing while you boost, with a kick when you crash. Free in menus and when paused. The game is unchanged."));
        {
            const int pct = std::clamp(s.adaptive_triggers_strength, 10, 100) / 10 * 10;
            t.rows.push_back(slider(kRowAdaptiveStrength, "TRIGGER STRENGTH", 10, std::size_t(pct / 10 - 1), std::to_string(pct) + "%",
                                    "How strongly the adaptive triggers push back and buzz. 100% is the full effect."));
        }
        // how the inputs behave while driving (each changes the input the game gets; off / Hold is the original)
        t.rows.push_back(section(36, "DRIVING"));
        t.rows.push_back(toggle(kRowAnalogPedals, "ANALOG TRIGGERS", s.analog_pedals,
                                "On: a trigger set to accelerate or brake works gradually, like a pedal (light pressure, light "
                                "throttle). Both triggers together still powerslide. Off: a trigger acts as a button."));
        {   // deadzone (1.4.1): the host-side zone of each stick axis (src/native/input_keys.h GamepadTuning::stick_dead_zone)
            const int pct = std::clamp(s.stick_dead_zone, 0, 50) / 2 * 2;
            t.rows.push_back(slider(kRowStickDeadZone, "STICK DEAD ZONE", 26, std::size_t(pct / 2), std::to_string(pct) + "%",
                                    "How far a stick moves from the centre before the game sees it, on each axis. A smaller zone "
                                    "steers at smaller stick angles; past the zone the stick's travel still reaches full lock. "
                                    "Changes the input the game gets; 24% is the original."));
        }
        t.rows.push_back(choice(kRowBoostMode, "BOOST", {"Hold", "Toggle"}, std::size_t(std::clamp(s.boost_mode, 0, 1)),
                                "Toggle: press boost once to keep boosting, again to stop (also stops when you pause or the "
                                "race ends). Changes the input the game gets; Hold is the original."));
        t.rows.push_back(choice(kRowInstantRestart, "INSTANT RESTART", {"Off", "On"}, std::size_t(std::clamp(s.instant_restart, 0, 1)),
                                "On: F5, or SELECT + START on a controller, restarts the event while you drive, through the "
                                "game's own pause menu (RESTART, YES). The game gets those menu presses; Off is the original."));
        if (env.controls.on) {   // remap1 (src/native/input_bindings.h): the host's bindings editor (native_play's page)
            const Env::Controls& k = env.controls;
            t.rows.push_back(section(300, "BINDINGS"));
            t.rows.push_back(choice(kRowCtlPlayer, "PLAYER", {"Player 1", "Player 2", "Shortcuts"}, k.player,
                                    "Whose controls the rows below show. The keyboard is shared: player 2's keys (none at "
                                    "first) plug in a second controller for them. Shortcuts: the window's own keys (restart, "
                                    "fullscreen, screenshot, bug report, the tuning overlay, the settings sections) and photo "
                                    "mode's controls."));
            t.rows.push_back(choice(kRowCtlDevice, "DEVICE", {"Keyboard", "Controller"}, k.device,
                                    "The keyboard's keys, or the buttons, sticks and triggers of this player's controllers."));
            if (k.device == 1 && k.player < 2)   // padlayout (1.2.1)
                t.rows.push_back(choice(kRowCtlLayout, "CONTROLLER LAYOUT", {k.layout_auto, "Xbox", "PlayStation", "Nintendo", "Custom"},
                                        std::min<std::size_t>(k.layout, 4),
                                        "Which buttons do what on this player's controller. Auto: the layout of the controller's "
                                        "console, picked again when the controller changes: a PlayStation controller gets the PS2 "
                                        "game's, any other controller the original Xbox game's. Xbox, PlayStation: that layout on "
                                        "any controller. Nintendo: the Xbox layout by label, A confirms and boosts, B goes back and "
                                        "is the Crashbreaker. Custom: your own bindings in the rows below. Changing a binding below "
                                        "makes it Custom."));
            if (k.device == 0 && k.player < 2)
                t.rows.push_back(choice(kRowCtlView, "KEYS FOR", {"Driving", "Menus"}, k.view,
                                        "A key can do one thing while you drive and another in the menus (W accelerates, and "
                                        "moves up in a menu). The rows below show and change one of the two."));
            if (k.device == 1 && k.player < 2)   // padlayout: the controller's views
                t.rows.push_back(choice(kRowCtlView, "BUTTONS FOR", {"Driving", "Menus"}, k.view,
                                        "A button can do one thing while you drive and another in the menus (on the Xbox layout "
                                        "A boosts, and confirms in a menu). The rows below show and change one of the two."));
            std::uint32_t next = kActionCtlFirst;   // the rows without an id of their own, in order
            for (std::size_t a = 0; a < k.actions.size(); ++a) {
                const std::uint32_t id = k.actions[a].id ? k.actions[a].id : next++;
                if (!k.actions[a].id && id > kActionCtlLast) continue;
                Row r = note(id, k.actions[a].label, k.actions[a].value, k.actions[a].description);
                r.disabled = false;
                t.rows.push_back(r);
            }
            Row reset = note(kActionCtlReset, "RESET TO DEFAULTS", "Reset",
                             k.player < 2 ? "This player's keyboard or controller back to the original layout (the other device stays). "
                                            "To put one control back: SQUARE on it (the key bound to SQUARE on a keyboard)."
                                          : "The shortcuts' keys or buttons (this device) back to the original ones. To put one back: "
                                            "SQUARE on it (the key bound to SQUARE on a keyboard).");
            reset.disabled = false;
            t.rows.push_back(reset);
            Row reset_all = note(kActionCtlResetAll, "RESET ALL CONTROLS", "Reset all",
                                 "Everything back to the original layout: both players' keyboards and controllers, the gyro "
                                 "settings and the shortcuts.");
            reset_all.disabled = false;
            t.rows.push_back(reset_all);
            if (!k.status.empty()) t.rows.push_back(note(kRowCtlStatus, "LAST CHANGE", "Saved", k.status));
            if (k.gyro && k.player < 2) {   // pad1: gyro steering (opt-in, input-changing; per player, saved with the controls)
                t.rows.push_back(section(37, "GYRO"));
                t.rows.push_back(choice(kRowCtlGyroMode, "GYRO STEERING", {"Off", "Mix", "Replace"}, std::min<std::size_t>(k.gyro_mode, 2),
                                        "Steer by moving a controller that has a gyro (DualSense, DualShock 4, Switch Pro, Steam "
                                        "Deck). Mix: with the stick; Replace: instead of the stick's steering. While driving only. "
                                        "Changes the input the game gets; Off is the original."));
                t.rows.push_back(choice(kRowCtlGyroAxis, "GYRO AXIS", {"Tilt", "Turn"}, std::min<std::size_t>(k.gyro_axis, 1),
                                        "Tilt: lean the controller like a steering wheel (level is straight). Turn: turn it left "
                                        "and right (straight where you start driving)."));
                std::vector<std::string> sens;
                for (int v = 25; v <= 300; v += 25) sens.push_back(std::to_string(v) + "%");
                t.rows.push_back(choice(kRowCtlGyroSensitivity, "GYRO SENSITIVITY", sens, std::min<std::size_t>(k.gyro_sensitivity, sens.size() - 1),
                                        "How far to move for full lock: 100% is 40 degrees of tilt (30 of turn); 200% half that."));
                std::vector<std::string> dz;
                for (int v = 0; v <= 10; ++v) dz.push_back(std::to_string(v) + " DEG");
                t.rows.push_back(choice(kRowCtlGyroDeadZone, "GYRO DEAD ZONE", dz, std::min<std::size_t>(k.gyro_dead_zone, 10),
                                        "How far the controller moves from straight before it steers."));
                if (!k.gyro_recentre_labels.empty())
                    t.rows.push_back(choice(kRowCtlGyroRecentre, "GYRO RECENTRE", k.gyro_recentre_labels,
                                            std::min(k.gyro_recentre, k.gyro_recentre_labels.size() - 1),
                                            "The button that makes the controller's present position straight. It still does what "
                                            "it is bound to as well."));
            }
        } else if (env.launcher) {   // the launcher's Controllers page edits the same bindings
            t.rows.push_back(section(300, "BINDINGS"));
            Row page = note(kActionOpenControllers, "BUTTONS AND KEYS", "Controllers",
                            "The launcher's Controllers page: test your controllers, and change the buttons and keys of both "
                            "players, the shortcuts and the gyro steering.");
            page.disabled = false;
            t.rows.push_back(page);
        }
        c.tabs.push_back(std::move(t));
    }
    if (kAudioTab) {
        Tab t{"AUDIO", {}};
        audio_rows(t, s, env);
        c.tabs.push_back(std::move(t));
    }
    {
        Tab t{"GAME", {}};
        t.rows.push_back(section(38, "INTERFACE"));
        t.rows.push_back(choice(kRowGlyphs, "BUTTON PROMPTS", {"Auto", "PlayStation", "PS4 / PS5", "Xbox", "Nintendo", "Generic", "Keyboard"},
                                index_of(kPromptOrder, std::clamp(s.button_prompts, 0, 6)),
                                "The buttons the prompts show. Auto: the controller or keyboard you used last. PS4 / PS5: OPTIONS for START."));
        t.rows.push_back(toggle(kRowSkipHint, "VIDEO SKIP HINT", s.skip_hint,
                                "A corner hint with the button that skips the video playing. Every video plays unless you skip it."));
        // photorow1 (tools/native/pc_menu.h): the pause menu's PHOTO MODE row
        t.rows.push_back(toggle(kRowPhotoRow, "PHOTO MODE IN PAUSE MENU", s.photo_row,
                                "On: the race's pause menu has a PHOTO MODE row after SETTINGS, which opens photo mode (the key "
                                "P, or L3 + R3 on a controller, does too). Off: the pause menu is the game's own. From the next pause."));
        // settingsback (tools/native/settings_back.h): Back on the game's own SETTINGS pages
        t.rows.push_back(choice(kRowSettingsBack, "SETTINGS BACK BUTTON", {"Keep changes", "Cancel"}, std::size_t(s.settings_back_keeps ? 0 : 1),
                                "Leaving a page of DRIVER DETAILS > SETTINGS (GAMEPLAY, AUDIO, VIDEO, CONTROLLERS) with Back. "
                                "Keep changes: what you changed there stays. Cancel: Back puts the old values back, as on the PS2 "
                                "(confirm keeps them)."));
        t.rows.push_back(choice(kRowFps, "FPS COUNTER", {"Off", "Minimal", "Standard", "Detailed"}, std::size_t(std::clamp(s.fps_view, 0, 3)),
                                "A frame-rate readout in a corner. Minimal: a small plate with the number. Standard: also the "
                                "1% low. Detailed: a big plate with a frame-time graph, the average, the latency and the render settings. F3 cycles the views."));
        t.rows.push_back(choice(kRowFpsCorner, "FPS COUNTER POSITION", {"Top left", "Top right", "Bottom left", "Bottom right"},
                                std::size_t(std::clamp(s.fps_corner, 0, 3)), "The corner the FPS counter sits in."));
        // options3 (src/b3replay/driverlabels.h)
        t.rows.push_back(choice(kRowDriverLabels, "DRIVER LABELS", {"Off", "Names", "Names + distance", "Distance"},
                                std::size_t(std::clamp(s.driver_labels, 0, 3)),
                                "Over the rival cars in a race: each driver's name, the distance to them, or both. Drawn only."));
        t.rows.push_back(section(39, "LANGUAGE AND UNITS"));
        {   // 1.0.1 (b3asset/language.h): the game's text in an imported language; English is the game's own
            // eudisc: on a European disc no "English" first (no US text): the available ones, the disc's default shown
            // for the empty setting (env.disc_language)
            const bool eu = !env.disc_language.empty();
            std::vector<std::string> names;
            if (!eu) names.push_back("English");
            std::size_t at = 0;
            bool found = false;
            for (std::size_t k = 0; k < env.languages.size(); ++k) {
                names.push_back(env.languages[k].second);
                if (env.languages[k].first == s.language) at = k + (eu ? 0 : 1), found = true;
            }
            if (eu && !found)
                for (std::size_t k = 0; k < env.languages.size(); ++k)
                    if (env.languages[k].first == env.disc_language) at = k;
            // langask: then the ones not imported (a pick asks for the import; the setting stays until it is done)
            for (const auto& l : env.languages_missing) names.push_back(l.second);
            // whole sentences, so that translate() finds each one (i18n.h)
            std::string desc = "The language of the game's own text and of these settings: menus, messages, hints and event names. ";
            desc += env.language_import ? "Other languages come from your own European copy of the game: IMPORT LANGUAGES copies them from its disc image once."
                                        : "Other languages come from your own European copy of the game (the launcher's IMPORT LANGUAGES).";
            desc += " Applies at the next start.";
            if (!eu && !s.language.empty() && at == 0) desc += " The chosen language (" + s.language + ") is not imported: English is used.";
            t.rows.push_back(choice(kRowLanguage, "LANGUAGE", names, at, desc));
            if (env.language_import) {
                std::string idesc = "Choose a European disc image (or its folder) of Burnout 3: Takedown: its languages are copied "
                                    "to this PC (two small files each); the disc is not needed afterwards.";
                // textfit (1.4.1): with a status (what the chosen disc gave and has), the status in place of the general
                // sentence on the DJ / training rows (the description fits the launcher's footer)
                if (env.language_status.empty())
                    idesc += " Its DJ voices (about 300 MB a language) and race training videos (about 130 MB a language) can then be imported in the rows below.";
                else
                    idesc += " " + env.language_status;
                Row imp = note(kActionImportLanguages, "IMPORT LANGUAGES", "Choose disc", idesc);
                imp.disabled = false;
                t.rows.push_back(imp);
            }
            // 1.3.0 (b3asset/language.h dj_*): the DJ in the chosen language, or the English one with translated menus
            if (!env.languages.empty() || !s.language.empty())
                t.rows.push_back(choice(kRowDjVoice, "VOICES", {"Language", "English"}, std::size_t(std::clamp(s.voices, 0, 1)),
                                        "The Crash FM DJ and the race training's narrator. Language: they speak the chosen LANGUAGE "
                                        "(French, German, Italian and Spanish have their own; UK English, Dutch and Swedish have the "
                                        "English voices, as on their discs). The training's narration is on your disc already; the "
                                        "DJ's lines need importing (the DJ VOICE rows of the launcher). English: the US voices, with "
                                        "the menus in your language. Applies at the next start."));
            if (env.language_import)
                for (const Env::DjVoice& d : env.dj_voices) {
                    std::uint32_t id = 0;
                    for (const std::string& c : {std::string("FR"), std::string("GE"), std::string("IT"), std::string("SP")}) {
                        if (c == d.code) break;
                        ++id;
                    }
                    if (id > kActionDjLast - kActionDjFirst) continue;
                    const auto mb = [](std::uint64_t b) { return std::to_string((b + (1u << 19)) >> 20); };
                    std::string value, desc;
                    if (d.progress >= 0) {
                        value = "Cancel (" + std::to_string(std::clamp(d.progress, 0, 100)) + " %)";
                        desc = d.training ? "Copying the training videos from the disc. Cancel stops it and keeps nothing."
                                          : "Copying the DJ's lines from the disc. Cancel stops it and keeps nothing.";
                    } else if (d.imported_bytes) {
                        value = "Remove (" + mb(d.imported_bytes) + " MB)";
                        desc = d.training ? "Imported: the race training videos in this language are on this PC. Remove deletes them; "
                                            "the training then shows the English pictures."
                                          : "Imported: the DJ's lines in this language are on this PC. Remove deletes them; the DJ is then English.";
                    } else {
                        value = "Import (" + mb(d.disc_bytes) + " MB)";
                        desc = d.training ? "Copies the race training videos' pictures in this language (their on-screen text) from the "
                                            "chosen disc to this PC, once. Without them the training shows the English pictures with the "
                                            "narration in your language."
                                          : "Copies the DJ's lines in this language from the chosen disc to this PC, once.";
                        desc += " Needs " + mb(d.disc_bytes) + " MB of free space.";
                    }
                    if (!env.dj_status.empty()) desc += " " + env.dj_status;   // the last import's result (not translated)
                    Row r = note((d.training ? kActionTrainingFirst : kActionDjFirst) + id, (d.training ? "TRAINING VIDEOS: " : "DJ VOICE: ") + d.name,
                                 value, desc);
                    r.disabled = false;
                    t.rows.push_back(r);
                }
        }
        // units1 (tools/native/speed_units.h): the game's own words (kph / mph, KM / MILES, M / FT)
        t.rows.push_back(choice(kRowSpeedUnits, "SPEED UNITS", {"MPH", "KM/H"}, std::size_t(std::clamp(s.speed_units, 0, 1)),
                                "Speeds and distances in miles or kilometres: the speedometer, the distance messages, "
                                "records and stats. MPH is the original US game's. The speedometer changes from the next race."));
        t.rows.push_back(choice(kRowDateFormat, "DATE FORMAT", {"Month/Day/Year", "Day/Month/Year"}, std::size_t(std::clamp(s.date_format, 0, 1)),
                                "How the game writes dates, such as a profile's DATE OF SAVE. Month/Day/Year is the original US game's."));
        t.rows.push_back(section(14, "MODES"));
        // ghost1 (Time Attack ghosts, src/b3replay/ghost.h)
        t.rows.push_back(choice(kRowGhost, "GHOST", {"Off", "Best lap"}, std::size_t(std::clamp(s.ghost, 0, 1)),
                                "Best lap: your laps in Time Attack are kept, and the best one on the track races with you as a "
                                "see-through car. Drawn only: the game never knows it is there."));
        // speedrun1 (remaster-features §5 "Speedrun support", src/b3replay/speedrun.h)
        t.rows.push_back(choice(kRowSpeedrunTimer, "SPEEDRUN TIMER", {"Off", "Event", "Event + splits"},
                                std::size_t(std::clamp(s.speedrun_timer, 0, 2)),
                                "The event's time from the start signal to the finish, in game time (the game's own timer: the "
                                "result screen's numbers), with your best per event and car. Event + splits: each lap too. Drawn only."));
        // replay1 (replay files, src/native/replay_file.h)
        t.rows.push_back(toggle(kRowRecordReplays, "RECORD REPLAYS", s.record_replays != 0,
                                "On: each session, from the start of the game to its end, is kept as a replay file that "
                                "plays it again exactly (the launcher's Replays page). The newest 20 are kept. Applies at the next start."));
        // accessibility (remaster-features "Accessibility")
        t.rows.push_back(section(13, "ACCESSIBILITY"));
        t.rows.push_back(choice(kRowFlashes, "SCREEN FLASHES", {"Full", "Reduced"}, std::size_t(std::clamp(s.screen_flashes, 0, 1)),
                                "Reduced tones down full-screen white flashes and the flicker of camera changes. Drawn only."));
        t.rows.push_back(choice(kRowHudColour, "HUD COLOUR FILTER", {"Off", "Deuteranopia", "Protanopia", "Tritanopia"},
                                std::size_t(std::clamp(s.hud_colour_filter, 0, 3)),
                                "Shifts the HUD's and menus' colours so that they stay apart for colour-blind players. "
                                "The race itself is not changed."));
        // textsize1: the race HUD's components scaled about their own anchors (a11y.h); the menus stay at 100 %
        t.rows.push_back(choice(kRowHudSize, "HUD SIZE", {"100%", "115%", "130%", "150%"}, std::size_t(std::clamp(s.hud_size, 0, 3)),
                                "Draws the race HUD larger: position, lap, boost, speed, scores and the race's messages, each "
                                "grown from its corner. Menus keep their size. Drawn only."));
        // BOOST (Hold / Toggle) is with the driving inputs now: a pointer where an accessibility setting is looked for
        t.rows.push_back(note(kRowBoostElsewhere, "BOOST HOLD OR TOGGLE", "Controls",
                              "Boost by holding the button, or press once to boost and again to stop: CONTROLS > DRIVING > BOOST."));
        // behaviour rows that were on DISPLAY, INTERFACE and SAVES
        t.rows.push_back(section(40, "STARTING AND LOADING"));
        t.rows.push_back(toggle(kRowFastLoading, "FAST LOADING", s.fast_loading,
                                "Loading screens go as fast as this computer can. The game is the same, only the wait is "
                                "shorter; the loading screen's sound is muted meanwhile."));
        t.rows.push_back(toggle(kRowPauseUnfocused, "PAUSE WHEN UNFOCUSED", s.pause_unfocused,
                                "The game holds while its window is in the background, never while you are online (the native game only)."));
        // launchskip1: the launcher's own start (src/b3launcher/core.h skip_launcher); the game only keeps the setting.
        // In the game too: a player who turned it off never sees the launcher. settingsui: the launcher shows it on its
        // own LAUNCHER tab (launcher_at_start_row)
        if (!env.launcher) t.rows.push_back(launcher_at_start_row(s));
        if (!env.launcher && env.portable.shown) t.rows.push_back(portable_row(env.portable, false));   // portable mode (1.3.0)
        // gamemods1 (tools/native/boot_boost.h): START AT
        t.rows.push_back(choice(kRowBootTo, "START AT", {"Intro films", "Title screen", "Main menu, profile 1", "Main menu, profile 2",
                                                         "Main menu, profile 3"},
                                std::size_t(std::clamp(s.boot_to, 0, 4)),
                                "Where the game starts after it has loaded. Title screen: the intro films are not played. "
                                "Main menu: also Start on the title and that profile loaded, as LOAD PROFILE does; a profile "
                                "the save does not hold leaves the game's profile choice. Applies at the next start."));
        t.rows.push_back(choice(kRowSaveScreens, "SAVE SCREENS", {"Hide", "Show"}, s.hide_save_screens ? 0 : 1,
                                "Hide: the AUTOSAVE page after a race is skipped quickly and not shown, as the game's card "
                                "messages are. The save and the game are the same. Show: the page as on the PS2."));
        if (!kAudioTab) audio_rows(t, s, env);   // the fallback: eight tabs, the music last on GAME
        c.tabs.push_back(std::move(t));
    }
    {   // extras (2026-11-23; docs/pc-settings.md §7.46): the port's gameplay and content additions, each off by default:
        // with every row off, the game plays as it shipped (the visual ones are on GRAPHICS / DISPLAY with the presets)
        Tab t{"EXTRAS", {}};
        constexpr const char* kRowOn = "On: SINGLE EVENT's SELECT OPTIONS has this row. Off: the game's own page.";
        t.rows.push_back(section(51, "PROGRESS"));   // extrascount (1.4.1)
        // records3: RECORDS WITH EXTRAS (was EXTRAS COUNT FOR PROGRESS; the ini key extras_count, 1 Your records)
        t.rows.push_back(choice(kRowExtrasCount, "RECORDS WITH EXTRAS", {"Own boards", "Your records"}, s.extras_count ? 1 : 0,
                                "Where the records of races with extras that change gameplay go. Own boards: each set of "
                                "options keeps its records on a board of its own; DRIVER DETAILS > RECORDS shows them (RECORDS "
                                "BOARD). Your records: they go on your save's records like the game's own, with your ghosts and "
                                "best times in the usual folders, and the PARTY MODES count too. Races with gameplay mods always "
                                "keep their own records."));
        // achl10n (1.6.0): PARTY MODES PROGRESS (tools/native/records_rules.h; the word's bit 31)
        t.rows.push_back(toggle(kRowPartyModesCount, "PARTY MODES PROGRESS", s.party_modes_count,
                                "On: races with PARTY MODES count for your profile's progress (totals, unlocks) and for "
                                "achievements; their records stay on a board of their own. Off: they count for neither, as "
                                "before. Applies from the next race."));
        // unlockall (1.6.0): UNLOCK EVERYTHING (tools/native/unlock_all.h)
        t.rows.push_back(toggle(kRowUnlockEverything, "UNLOCK EVERYTHING", s.unlock_everything,
                                "On: every car, event and track is open (not online). Races while it is on don't count for "
                                "your progress: no medals, unlocks, totals or achievements; their records go on a board of "
                                "their own. Your own progress is kept: turn it off and your own unlocks come back."));
        // records5 (tools/native/achievements.h)
        t.rows.push_back(toggle(kRowAchievementPopups, "ACHIEVEMENT POPUPS", s.achievement_popups,
                                "On: an achievement unlocked in a race shows a small popup on its results page. Off: none; your "
                                "achievements are kept either way (the launcher's STATS page lists them)."));
        t.rows.push_back(section(45, "SINGLE EVENT"));
        t.rows.push_back(toggle(kRowExtraEliminator, "ELIMINATOR", s.extra_eliminator,
                                "On: SINGLE EVENT's SELECT MODE has a fifth mode, ELIMINATOR: the last car is out at the end of "
                                "each lap. Off: the game's four modes."));
        t.rows.push_back(toggle(kRowExtraMoreRivals, "MORE RIVALS", s.extra_more_rivals,
                                "On: a SINGLE EVENT race's RIVALS row goes up to 7, for 8 cars. Off: up to 5, as in the game."));
        t.rows.push_back(section(46, "SELECT OPTIONS"));
        const std::pair<std::uint32_t, const char*> race_rows[] = {
            {kRowExtraTraffic, "TRAFFIC"}, {kRowExtraLaps, "LAPS"}, {kRowExtraRoadRageRivals, "ROAD RAGE RIVALS"},
            {kRowExtraTimedElimination, "TIMED ELIMINATION"},
            {kRowExtraTransmission, "TRANSMISSION"}, {kRowExtraStart, "START"}, {kRowExtraRivalStyle, "RIVAL STYLE"},
            {kRowExtraBurnoutPoints, "BURNOUT POINTS"}, {kRowExtraTimeLimit, "TIME LIMIT"},
            {kRowExtraTrafficPattern, "TRAFFIC PATTERN"}, {kRowExtraRivalsCars, "RIVALS' CARS"}, {kRowExtraTrafficCheck, "TRAFFIC CHECK"},
        };
        for (const auto& [id, label] : race_rows) t.rows.push_back(toggle(id, label, extra_row_on(s, id), kRowOn));
        if (s.extra_rivals_cars)   // mixedtraffic
            t.rows.push_back(toggle(kRowExtraMixedTraffic, "TRAFFIC IN MIXED", s.extra_mixed_traffic,
                                    "On: RIVALS' CARS Mixed also draws from the TRAFFIC and TRAFFIC SPECIAL series, so a rival can "
                                    "race in a car, van, bus or big rig from the traffic. A gameplay change: best times and records "
                                    "are kept apart."));
        t.rows.push_back(section(47, "SELECT CAR"));
        t.rows.push_back(toggle(kRowExtraHeavyweights, "HEAVYWEIGHTS", s.extra_heavyweights,
                                "On: the HEAVYWEIGHTS series in every SINGLE EVENT mode. Off: in Crash only, as in the game."));
        t.rows.push_back(toggle(kRowExtraTrafficSeries, "TRAFFIC SERIES", s.extra_traffic_series,
                                "On: SINGLE EVENT's SELECT CAR has the TRAFFIC and TRAFFIC SPECIAL series: drive a car, bus or "
                                "tuk-tuk from the traffic."));
        t.rows.push_back(toggle(kRowExtraCustomCars, "CUSTOM CARS", s.extra_custom_cars != 0,
                                "On: the car mods in your custom cars folder, as the CUSTOM series. Applies at the next start."));
        t.rows.push_back(toggle(kRowExtraBetaCars, "BETA CARS", s.extra_beta_cars != 0,
                                "On: the prototype cars the launcher imported, as the BETA series. Applies at the next start."));
        if (s.extra_custom_cars != 0)   // custcars
            t.rows.push_back(toggle(kRowExtraCustomInSeries, "CUSTOM CARS IN THEIR SERIES", s.extra_custom_in_series,
                                    "On: in SINGLE EVENT each CUSTOM car is listed in its donor's class series, after the game's cars, "
                                    "and no longer in CUSTOM. A class with more cars than its page holds goes on in its SERIES 2 page "
                                    "and later ones, right after it."));
        if (s.extra_custom_cars != 0 || s.extra_beta_cars != 0)   // wtextra
            t.rows.push_back(toggle(kRowExtraWorldTourCars, "EXTRA CARS IN WORLD TOUR", s.extra_world_tour_cars,
                                    "On: the CUSTOM and BETA cars in World Tour too, each among the cars of its donor's class, "
                                    "always available. Your World Tour progress counts; best times and records are kept apart."));
        if (s.extra_custom_cars != 0 || s.extra_beta_cars != 0)   // customrivals
            t.rows.push_back(toggle(kRowExtraCustomRivals, "RIVALS USE CUSTOM CARS", s.extra_custom_rivals,
                                    "On: the CUSTOM and BETA cars race as rivals too, each in place of a rival of its donor's class, "
                                    "at least one when one fits. In SINGLE EVENT, and in World Tour with EXTRA CARS IN WORLD TOUR on "
                                    "(not in Face-Offs). A gameplay change: best times and records are kept apart."));
        t.rows.push_back(toggle(kRowExtraCarViewer, "CAR VIEWER", s.extra_car_viewer,
                                "On: YOUR GARAGE opens the game's leftover car viewer."));
        t.rows.push_back(toggle(kRowTrackShowroom, "TRACK SHOWROOM", s.track_showroom,   // trackroom
                                "On: SELECT CAR shows your car on the chosen track, at the race's start, under its sky and light, "
                                "instead of in the garage (Single Event and World Tour). The garage shows while the track loads; "
                                "two-player and online races keep it. Drawn only."));
        // wttraffic (tools/native/race_options.h, traffic_check.h): World Tour's race events with these, at each event's
        // load; off (the game's) by default; World Tour's progress and records count with them
        t.rows.push_back(section(50, "WORLD TOUR"));
        t.rows.push_back(choice(kRowWorldTourTraffic, "TRAFFIC IN WORLD TOUR", {"Off", "Light", "Normal", "Busy", "Heavy", "Extreme", "Bumper to bumper"},
                                std::size_t(std::clamp(s.world_tour_traffic, 0, 6)),
                                "World Tour's race events with this much traffic, as SELECT OPTIONS' TRAFFIC row. Normal: the "
                                "game's. Not in Crash events or events that give you a car. Your World Tour progress and records "
                                "count as usual. Bumper to bumper fills the road with traffic: heavy on the PC."));
        t.rows.push_back(choice(kRowWorldTourTrafficCheck, "TRAFFIC CHECK IN WORLD TOUR", {"Off", "Revenge", "Extreme"},
                                std::size_t(std::clamp(s.world_tour_traffic_check, 0, 2)),
                                "World Tour's race events with traffic checking, as SELECT OPTIONS' TRAFFIC CHECK row. Not in "
                                "Crash events or events that give you a car. Your World Tour progress and records count as usual."));
        t.rows.push_back(choice(kRowWorldTourRivalColours, "RIVAL COLOURS IN WORLD TOUR", {"Game", "Chosen", "Rainbow"},   // wtcolours
                                std::size_t(std::clamp(s.world_tour_rival_colours, 0, 2)),
                                "The paints of World Tour's rivals. Chosen: rivals 1 to 5 in the paints set in CAR > RIVALS. "
                                "Rainbow: each rival in a colour its car does not have yet in the event, so a race of one car is "
                                "a rainbow. Game: the game's. Only the paint changes."));
        // gameopts (tools/native/game_options.h): the gameplay options, off by default; their races keep their results apart
        t.rows.push_back(section(41, "GAMEPLAY"));
        t.rows.push_back(toggle(kRowMirrorMode, "MIRROR MODE", s.mirror_mode,
                                "Single races and two-player races on mirrored tracks: the world is drawn reversed left to right "
                                "and the steering follows it, so left still steers left on the screen. The HUD is not mirrored; "
                                "the writing on signs is. These races keep their results apart from your records. "
                                "Applies from the next race."));
        // gamemods1: Off / Traffic only / Full (Full: the rivals and the other player caught in the blast too, a car it wrecks
        // counted as your Aftertouch Takedown; game_options.h blast)
        t.rows.push_back(choice(kRowCrashbreakerAll, "CRASHBREAKER IN EVERY MODE", {"Off", "Traffic only", "Full"},
                                s.crashbreaker_all ? (s.crashbreaker_full ? 2u : 1u) : 0u,
                                "After a crash in a single or two-player race, Time Attack or Road Rage, the CRASHBREAKER button "
                                "blows your wreck up as in Crash mode, wrecking the traffic around it. Full: the rivals and the "
                                "other player in the blast are wrecked too, each counted as your Aftertouch Takedown. These races keep "
                                "their results apart from your records. Applies from the next race."));
        if (s.crashbreaker_all)   // (its companion, only with it on)
            t.rows.push_back(choice(kRowCrashbreakerCars, "CRASHBREAKER AFTER", {"0", "1", "2", "3"},
                                    std::size_t(std::clamp(s.crashbreaker_cars, 0, 3)),
                                    "How many vehicles your crash must hit before the CRASHBREAKER button works, as Crash mode "
                                    "counts them (races have less traffic, so fewer). 0: ready as soon as you crash. "
                                    "Applies from the next race."));
        // trafficcheck (tools/native/traffic_check.h): TRAFFIC CHECK for two-player races (Single Event: SELECT OPTIONS' row),
        // off by default; its races keep their results apart
        t.rows.push_back(choice(kRowTrafficCheck, "TRAFFIC CHECK (2 PLAYERS)", {"Off", "Revenge", "Extreme"},
                                std::size_t(std::clamp(s.traffic_check, 0, 2)),
                                "Two-player races: ram a car, van or lorry going your way and it is launched ahead instead of "
                                "wrecking you, for boost and a scored chain, as in Burnout Revenge. A car you check that hits your "
                                "rival takes them out for you. Revenge: oncoming traffic, buses and big rigs still crash you. Extreme: "
                                "they are shoved aside too. Single races have their own TRAFFIC CHECK row on SELECT OPTIONS. "
                                "These races keep their results apart from your records."));
        // wreckcontact (tools/native/game_options.h): off by default; its races keep their results apart
        t.rows.push_back(choice(kRowWreckContact, "WRECK CONTACT", {"Original", "Revenge"}, std::size_t(std::clamp(s.wreck_contact, 0, 1)),
                                "What touching a wreck does to you in single and two-player races. Original: hit a crashed car "
                                "hard and you crash too. Revenge: as in Burnout Revenge, a wreck never crashes you; pushing it "
                                "slows you down. Your own wreck still takes rivals down. These races keep their results apart "
                                "from your records. Applies from the next race."));
        // nemesisagg (tools/native/nemesis.h): off by default; with NEMESIS on its races keep their results apart
        t.rows.push_back(toggle(kRowNemesisAggression, "NEMESIS AGGRESSION", s.nemesis_aggression,
                                "Your nemesis hunts you: it drives as the rivals in Road Rage do, at the highest aggression the "
                                "game gives a rival, so it keeps up with you, comes back after every attack and tries to take you "
                                "down. Works with NEMESIS (CAR > RIVALS) on. These races keep their results "
                                "apart from your records. Applies from the next race."));
        // aiopts (GitHub #26; tools/native/ai_options.h): the race-mode rivals' AI and the traffic's manners, the game's by
        // default; their races keep their results apart
        t.rows.push_back(choice(kRowAiCatchup, "CATCH-UP", {"Game's", "Off"}, std::size_t(std::clamp(s.ai_catchup, 0, 1)),
                                "The rivals' catch-up in single and two-player races. Game's: a rival behind you gets a burst of "
                                "speed to come back at you, and later in the race a rival near you holds back to just below your "
                                "speed. "
                                "Off: every rival drives its own race, so one you leave behind stays behind and one ahead of you "
                                "does not wait for you. Road Rage's rivals are the game's. These races keep their results apart "
                                "from your records. Applies from the next race."));
        t.rows.push_back(choice(kRowRivalAggression, "RIVAL AGGRESSION", {"Off", "Low", "Game's", "High"},
                                index_of(kAggrOrder, std::clamp(s.rival_aggression, 0, 3)),
                                "How hard the rivals go after you in single and two-player races. Off: they never attack you, "
                                "they only race. Low: they attack less often and give up sooner. High: they attack more often, "
                                "from further away, and keep at it. Road Rage's rivals and a NEMESIS AGGRESSION nemesis are the "
                                "game's. These races keep their results apart from your records. Applies from the next race."));
        t.rows.push_back(choice(kRowRivalFights, "RIVAL FIGHTS", {"Off", "Game's", "More"},
                                index_of(kFightsOrder, std::clamp(s.rival_fights, 0, 2)),
                                "Whether the rivals fight each other in single and two-player races. Game's: a rival attacking "
                                "you turns on another rival it rubs against. Off: rivals never attack each other. More: rivals "
                                "also pick fights with rivals near them. These races keep their results apart from your records. "
                                "Applies from the next race."));
        t.rows.push_back(choice(kRowTrafficManners, "TRAFFIC MANNERS", {"Off", "Game's", "Polite", "Polite, no lane changes"},
                                index_of(kMannersOrder, std::clamp(s.traffic_manners, 0, 3)),
                                "How the traffic reacts to you in single and two-player races. Game's: a vehicle you are about "
                                "to clip edges aside, further when you sound the horn. Off: the traffic never moves aside for "
                                "you. Polite: it moves aside earlier and further, as if you always sounded the horn. Polite, no "
                                "lane changes: and no vehicle near you changes lane in front of you. Fewer near misses, so less "
                                "boost. Not with KAMIKAZE TRAFFIC. These races keep their results apart from your records. "
                                "Applies from the next race."));
        // trafficboom (tools/native/traffic_explosions.h): Burnout Revenge's traffic, off by default; their races keep their
        // results apart
        t.rows.push_back(choice(kRowCrashMass, "CRASHING MASS", {"Original", "Revenge"}, std::size_t(std::clamp(s.crash_mass, 0, 1)),
                                "How heavy a crashed vehicle is in single and two-player races. Original: as heavy as when it "
                                "drove. Revenge: as in Burnout Revenge, a wreck is heavier (cars by half again, vans twice, "
                                "lorries and buses three times), so it ploughs through the traffic it hits. These races keep "
                                "their results apart from your records. Applies from the next race."));
        t.rows.push_back(choice(kRowTrafficExplosions, "TRAFFIC EXPLOSIONS", {"Off", "Checked cars", "Hard hits", "Both"},
                                std::size_t(std::clamp(s.traffic_explosions, 0, 3)),
                                "Wrecks that blow up when they hit something, in single and two-player races, wrecking the "
                                "traffic around them. Checked cars: a car you check (TRAFFIC CHECK) explodes when it hits "
                                "another vehicle. Hard hits: any wreck explodes in a big enough hit. Both: checked cars and hard hits. The harder "
                                "the hit, the bigger the blast. These races keep their results apart from your records. "
                                "Applies from the next race."));
        if (s.traffic_explosions > 0)   // (its companion, only with it on)
            t.rows.push_back(choice(kRowExplosionRivals, "BLAST CATCHES RIVALS", {"As Crashbreaker", "Always", "Never"},
                                    std::size_t(std::clamp(s.explosion_rivals, 0, 2)),
                                    "Whether a traffic explosion wrecks the rivals in it too. As Crashbreaker: only with "
                                    "CRASHBREAKER IN EVERY MODE on Full. A rival wrecked by a car you checked counts as your "
                                    "takedown. Your own car is never caught. Applies from the next race."));
        t.rows.push_back(toggle(kRowCrashbreakerTiers, "CRASHBREAKER TIERS", s.crashbreaker_tiers,
                                "On: the more vehicles your crash has hit when you press CRASHBREAKER, the bigger the blast: "
                                "your car's own up to 2 vehicles, a bigger one from 3, the biggest from 6. In Crash mode and "
                                "with CRASHBREAKER IN EVERY MODE. These races keep their results apart from your records. "
                                "Applies from the next race."));
        // options3 (tools/native/game_mods.h)
        t.rows.push_back(choice(kRowDeformation, "DEFORMATION", {"None", "50%", "100%", "150%", "200%"},
                                index_of(kDeformOrder, std::clamp(s.deformation, 0, 4)),
                                "How much the cars' bodies crumple when they hit something, in Single Event and two-player races. "
                                "100% is the original game's. "
                                "Another amount changes the race after the first hard hit, so these races keep their results "
                                "apart from your records. Applies from the next race."));
        // rrparts1 (tools/native/road_rage_parts.h): gameplay, so the race's records are kept apart
        t.rows.push_back(choice(kRowRoadRageParts, "ROAD RAGE PARTS", {"Game", "All loose"}, std::size_t(std::clamp(s.road_rage_parts, 0, 1)),
                                "All loose: in a single-event Road Rage, every loose part can come off a damaged car, not only the ones the game lets go. "
                                "Loose parts are physical, so the race is not the original: its records are kept apart. "
                                "Game: the original."));
        // gamemods1 (tools/native/game_limits.h): the game's two limits, kept by default (On: the change)
        t.rows.push_back(toggle(kRowIdlePause, "NO IDLE PAUSE", !s.idle_pause,
                                "On: a race never pauses itself. Off: as in the game, it pauses after 5 minutes without input."));
        t.rows.push_back(toggle(kRowLongEventEnd, "NO EVENT TIME LIMIT", !s.long_event_end,
                                "On: an event goes on until it ends the normal way; one kept going past the game's limit keeps no "
                                "records. Off: as in the game, an event still running after 25 to 40 minutes is ended for every car."));
        // party1 (tools/native/party_modes.h): PARTY MODES, off by default; their races keep their results apart
        t.rows.push_back(section(42, "PARTY MODES"));
        constexpr const char* kApart = " These races keep their results apart from your records. Applies from the next race.";
        t.rows.push_back(choice(kRowPartyCrazyAi, "CRAZY AI PHYSICS", {"Off", "Basic", "Local Wildlife", "Mayhem"},
                                std::size_t(std::clamp(s.party_crazy_ai, 0, 3)),
                                std::string("The rivals' physics go haywire: their wheels never leave the road as far as the game "
                                            "knows, and gravity barely holds them. Local Wildlife: they tumble without crashing. "
                                            "Mayhem: a rival that flips over blows up. Your own car drives as usual.") + kApart));
        t.rows.push_back(toggle(kRowPartyTukTuks, "TUK-TUKS", s.party_tuk_tuks,
                                std::string("In SINGLE EVENT, you and every rival drive the tuk-tuk from the city traffic, with the "
                                            "engine sound and handling of a compact. Crash events too.") + kApart));
        t.rows.push_back(choice(kRowPartyMoonJump, "MOON JUMP", {"Off", "Low", "Medium", "High"}, std::size_t(std::clamp(s.party_moon_jump, 0, 3)),
                                std::string("Hold the MOON JUMP button to lift your car into the air (4 on the keyboard; a controller "
                                            "button can be set in CONTROLS).") + kApart));
        t.rows.push_back(toggle(kRowPartyCrash, "CRASH ON DEMAND", s.party_crash,
                                std::string("The CRASH button crashes your car at once (5 on the keyboard; a controller button can "
                                            "be set in CONTROLS).") + kApart));
        t.rows.push_back(toggle(kRowPartyAiDriver, "AI DRIVER BUTTON", s.party_ai_driver,
                                std::string("The AI DRIVER button hands your car to the game's own AI driver, and back on the next "
                                            "press (6 on the keyboard; a controller button can be set in CONTROLS).") + kApart));
        t.rows.push_back(toggle(kRowPartyKamikaze, "KAMIKAZE TRAFFIC", s.party_kamikaze,
                                std::string("Traffic close ahead of any race car throws itself at it. Expect many wrecks.") + kApart));
        // night and rain (1.4.0 as EXPERIMENTAL; nightout, 1.6.0: out of it), per race on SELECT OPTIONS (race_time.h,
        // weather §38); the section keeps its id (49)
        t.rows.push_back(section(49, "NIGHT AND RAIN"));
        t.rows.push_back(toggle(kRowExtraNight, "NIGHT", s.extra_night,
                                "On: SINGLE EVENT's SELECT OPTIONS has a TIME OF DAY row (Day / Night). Drawn only: your "
                                "progress and records count as usual."));
        if (s.extra_night)
            t.rows.push_back(choice(kRowNightWorldTour, "NIGHT IN WORLD TOUR", {"Off", "Always", "Random"},
                                    std::size_t(std::clamp(s.night_world_tour, 0, 2)),
                                    "World Tour's events at night: Always, or Random (each event as it starts). Drawn only: "
                                    "your progress and records count as usual."));
        t.rows.push_back(toggle(kRowExtraRain, "RAIN", s.extra_rain,
                                "On: SINGLE EVENT's SELECT OPTIONS has a WEATHER row (Clear / Rain). Drawn only: your "
                                "progress and records count as usual."));
        if (s.extra_rain)
            t.rows.push_back(choice(kRowRainWorldTour, "RAIN IN WORLD TOUR", {"Off", "Always", "Random"},
                                    std::size_t(std::clamp(s.rain_world_tour, 0, 2)),
                                    "World Tour's events in the rain: Always, or Random (each event as it starts). Drawn only: "
                                    "your progress and records count as usual."));
        if (s.extra_rain) {   // rainwet (1.6.0)
            t.rows.push_back(choice(kRowRainStrength, "RAIN STRENGTH", {"Light", "Normal", "Heavy"},
                                    std::size_t(std::clamp(s.rain_strength, 0, 2)),
                                    "How hard it rains: the falling rain, the spray, the drops on the lens, how wet the road and the "
                                    "cars look, and the rain's sound. Drawn only."));
        }
        t.rows.push_back(section(48, "REPLAYS"));
        // replayview (tools/native/replay_view.h)
        t.rows.push_back(toggle(kRowRaceReplay, "RACE REPLAY", s.replays != 0,
                                "On: a race's results page offers REPLAY (F6, or Square / X): the game's own replay of the race you "
                                "have just driven. Every offline mode but Crash, which has its own. Your results, records and "
                                "progress stay as they were. Applies at the next start."));
        c.tabs.push_back(std::move(t));
    }
    if (env.profile > 0) {   // save1
        Tab t{"SAVES", {}};
        t.rows.push_back(note(kRowProfile, "SAVE FILE IN USE", "File " + std::to_string(env.profile),
                              "The game saves by itself to profile-" + std::to_string(env.profile) +
                                  ".sav in the save folder (its three profiles). Copy the file to take them to another computer."));
        std::vector<std::string> files;
        for (std::size_t k = 0; k < env.profile_used.size(); ++k)
            files.push_back("File " + std::to_string(k + 1) + (env.profile_used[k] ? "" : " (new)"));
        const int next = env.next_profile > 0 ? env.next_profile : env.profile;
        t.rows.push_back(choice(kRowSaveFile, "SAVE FILE AT START", files, std::size_t(std::clamp(next, 1, int(files.size())) - 1),
                                "Each save file holds three profiles of its own: more files, more profiles. Applies at the next start."));
        Row folder = note(kRowSaveFolder, "SAVE FOLDER", "Open", env.saves_folder);
        folder.id = kActionOpenSaveFolder;
        folder.disabled = false;
        t.rows.push_back(folder);
        Row ex = note(kActionExportSave, "EXPORT SAVE", "Export", "Writes this profile to a .sav file of your choice.");
        ex.disabled = false;
        t.rows.push_back(ex);
        Row im = note(kActionImportSave, "IMPORT SAVE", "Import",
                      "Replaces this profile with a saved game: a .sav, a PS2 save (.psu, .max, .xps) or a PCSX2 memory card "
                      "(.ps2, or a folder card). PCSX2's card is usually Mcd001.ps2 in its memcards folder." " Xbox and Takedawn saves work too: a profile file (Profile 1, Profile_1), the Xbox save folder, or a .zip of it." " Applies at the next start.");
        im.disabled = false;
        t.rows.push_back(im);
        if (!env.save_status.empty())
            t.rows.push_back(note(kRowSaveStatus, "LAST RESULT", env.save_status.find("FAILED") != std::string::npos ? "Failed" : "Done",
                                  env.save_status));
        c.tabs.push_back(std::move(t));
    }
    {   // sdk2b: the code mods' rows (a section per mod), then DEVELOPER MODS: the last row of the last tab
        Tab t{"MODS", env.mod_rows};
        // tune4 (the tuning console, docs/modding/tuning.md)
        t.rows.push_back(section(18, "DEVELOPER"));
        t.rows.push_back(toggle(kRowDeveloperMods, "DEVELOPER MODS", s.developer_mods != 0,
                                "On: the tuning console. A DEVELOPER tab here and F9 in a race show the game's tuning values "
                                "and let you change them (that changes gameplay; replays keep the changes). Applies at the next start."));
        c.tabs.push_back(std::move(t));
    }
    for (const Tab& t : env.extra_tabs) c.tabs.push_back(t);   // tune4: the host's tabs (DEVELOPER)
    return c;
}

std::vector<std::uint32_t> duplicate_ids(const Content& c) {
    std::map<std::uint32_t, int> seen;
    std::vector<std::uint32_t> out;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows)
            if (++seen[r.id] == 2) out.push_back(r.id);
    return out;
}

namespace {

// 1.1 (i18n.h): one language's table, looked up by the English text; the `{}` entries apart, longest first
struct Lookup {
    std::unordered_map<std::string, std::string> exact;
    // a `{}` entry: its key, the key's text around each `{}` (one more part than `{}`s), its translation
    // langfix: `joined`, per `{}`: the key joins it to a word with a bare space ("{} cars", "File {}"), so what it takes
    // must read as a value (value_like below); one set off by ": " or brackets takes any text (a reason, a status)
    struct Pattern { std::string key; std::vector<std::string> parts; std::string text; std::size_t literal = 0; std::vector<bool> joined; };
    std::vector<Pattern> patterns;
};
// (langfix: `reverse`, the same tables from each translation back to its English: the language check's "already
// translated")
const Lookup* lookup_for(const std::string& code, bool reverse = false) {
    static const auto build = [](bool back) {
        std::map<std::string, Lookup> m;
        for (const i18n::Table& t : i18n::kTables) {
            Lookup& l = m[t.code];
            // (back: each sentence of a translation a key of its own too, so that a part of a text made from it is
            // known: "In Datei 1 importiert (...)." of a two-sentence entry)
            std::vector<std::pair<std::string, std::string>> keys;
            for (std::size_t k = 0; k < t.count; ++k) {
                keys.push_back({back ? t.entries[k].text : t.entries[k].en, back ? t.entries[k].en : t.entries[k].text});
                if (!back) continue;
                const std::string tx = t.entries[k].text;
                for (std::size_t from = 0, end; from < tx.size(); from = end) {
                    const std::size_t a = tx.find(". ", from), j = tx.find("\xE3\x80\x82", from);
                    end = std::min(a == std::string::npos ? tx.size() : a + 1, j == std::string::npos ? tx.size() : j + 3);
                    if (from > 0 || end < tx.size()) keys.push_back({tx.substr(from, end - from), t.entries[k].en});
                    while (end < tx.size() && tx[end] == ' ') ++end;
                }
            }
            for (const auto& [en, text] : keys) {
                if (en.find("{}") == std::string::npos) {
                    l.exact.emplace(en, text);
                    continue;
                }
                Lookup::Pattern p{en, {}, text, 0, {}};
                for (std::size_t from = 0;;) {   // langstatus (1.4.1): any number of `{}`s
                    const std::size_t at = en.find("{}", from);
                    if (at != std::string::npos) {
                        const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
                        p.joined.push_back((at >= 2 && en[at - 1] == ' ' && word(en[at - 2])) ||
                                           (at + 3 < en.size() && en[at + 2] == ' ' && word(en[at + 3])));
                    }
                    p.parts.push_back(en.substr(from, at == std::string::npos ? std::string::npos : at - from));
                    p.literal += p.parts.back().size();
                    if (at == std::string::npos) break;
                    from = at + 2;
                }
                l.patterns.push_back(std::move(p));
            }
            std::stable_sort(l.patterns.begin(), l.patterns.end(), [](const Lookup::Pattern& a, const Lookup::Pattern& b) {
                return a.literal > b.literal;
            });
        }
        return m;
    };
    static const std::map<std::string, Lookup> all = build(false);
    if (reverse) {
        static const std::map<std::string, Lookup> back = build(true);
        const auto it = back.find(code);
        return it == back.end() ? nullptr : &it->second;
    }
    const auto it = all.find(code);
    return it == all.end() ? nullptr : &it->second;
}
// One key's text (an entry with or without `{}`), else the key itself
std::string key_text(const Lookup* l, const std::string& key) {
    if (!l) return key;
    if (const auto it = l->exact.find(key); it != l->exact.end()) return it->second;
    for (const Lookup::Pattern& p : l->patterns)
        if (p.key == key) return p.text;
    return key;
}
std::string fill_in(std::string out, const std::vector<std::string>& args, std::size_t first) {
    std::size_t put = 0;
    for (std::size_t k = first; k < args.size(); ++k) {   // each `{}` in order (the value never looked up)
        const std::size_t at = out.find("{}", put);
        if (at == std::string::npos) break;
        out.replace(at, 2, args[k]);
        put = at + args[k].size();
    }
    return out;
}
std::size_t holes(const std::string& s) {
    std::size_t n = 0;
    for (std::size_t at = s.find("{}"); at != std::string::npos; at = s.find("{}", at + 2)) ++n;
    return n;
}
std::string format_with(const Lookup* l, const std::string& pattern, const std::vector<std::string>& args) {
    const std::string whole = key_text(l, pattern);
    if (!l || whole != pattern || pattern.find(". ") == std::string::npos) return fill_in(whole, args, 0);
    // langfix: a pattern of several sentences the table has one by one: each sentence with its own values
    std::string out;
    std::size_t from = 0, used = 0;
    while (from < pattern.size()) {
        std::size_t end = pattern.find(". ", from);
        end = end == std::string::npos ? pattern.size() : end + 1;
        const std::string one = pattern.substr(from, end - from);
        if (!out.empty() && !(out.size() >= 3 && out.compare(out.size() - 3, 3, "\xE3\x80\x82") == 0)) out += ' ';
        std::vector<std::string> mine(args.begin() + std::ptrdiff_t(std::min(used, args.size())),
                                      args.begin() + std::ptrdiff_t(std::min(used + holes(one), args.size())));
        out += fill_in(key_text(l, one), mine, 0);
        used += holes(one);
        from = end;
        while (from < pattern.size() && pattern[from] == ' ') ++from;
    }
    return out;
}

// langfix: a text fill() made (include/b3settings/fill.h): its pattern translated, its values put in as they are;
// only a value that is itself a text fill() made (a reason inside a reason) is translated, a name never
// (depth: a reason in a reason in a reason at most; "{}" filled with a text is that text again: its value as it is)
std::string filled_text(const Lookup& l, const Filled& f, int depth = 0) {
    std::vector<std::string> values;
    for (const std::string& v : f.values) {
        Filled inner;
        values.push_back(depth < 4 && filled(v, &inner) ? filled_text(l, inner, depth + 1) : v);
    }
    return format_with(&l, f.pattern, values);
}

// langfix: what a `{}` may stand for when a text is matched against an entry: a value (a path, a number, a name, a code),
// never English words of the sentence itself. "{} cars" must not take "the cars" (it gave "the Autos": an English word
// left inside a translated phrase); such a text is translated whole by an entry of its own, or left as it is.
bool value_like(const std::string& v) {
    // (a path or a name with a sentence's words after it, "/mnt/x Set it on the Game Data page.": not a value either)
    static const char* const kWords[] = {" the ", " and ", " is ", " to ", " of ", " your ", " you ", " not ", " with ", " this "};
    const std::string padded = " " + v + " ";
    for (const char* w : kWords)
        if (padded.find(w) != std::string::npos) return false;
    bool letter = false;
    for (const char ch : v) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 'a' && u <= 'z') letter = true;
        else if (!(ch == ' ' || ch == '\'' || ch == '-' || ch == ',')) return true;   // a capital, a digit, a mark, a path, UTF-8
    }
    return !letter;
}
// langfix (review): what a nested `{}` of a reason whose pattern is not known may be looked up as: a reason's words (a
// lowercase start and more than one word, "too many redirects"), never a name ("Settings", "music", "alex": one word or
// a capital) -- a text fill() made is known and always taken
bool reason_like(const std::string& v) {
    return !v.empty() && v[0] >= 'a' && v[0] <= 'z' && v.find(' ') != std::string::npos;
}
// One label, value or sentence: the table's, a `{}` entry's with the text it stands for carried over, or itself (and
// then added to `missing` when given).
// (langfix: `nested`, for a reason: what a `{}` set off by brackets or ": " takes is itself translated when the table has
// it, "could not download it (too many redirects)")
std::string translate_one(const Lookup& l, const std::string& s, std::vector<std::string>* missing = nullptr, bool nested = false) {
    if (const auto it = l.exact.find(s); it != l.exact.end()) return it->second;
    if (Filled f; filled(s, &f)) return filled_text(l, f);   // langfix: its pattern known: nothing guessed
    for (const Lookup::Pattern& p : l.patterns) {
        // the parts in order, each `{}` standing for at least one character (a middle part: its first place after that)
        const std::string& head = p.parts.front();
        const std::string& tail = p.parts.back();
        if (s.size() < p.literal + (p.parts.size() - 1) || s.compare(0, head.size(), head) != 0 ||
            s.compare(s.size() - tail.size(), tail.size(), tail) != 0)
            continue;
        std::vector<std::string> args;
        std::size_t at = head.size();
        const std::size_t end = s.size() - tail.size();
        bool ok = true;
        for (std::size_t k = 1; k + 1 < p.parts.size() && ok; ++k) {
            const std::size_t f = at + 1 <= end ? s.find(p.parts[k], at + 1) : std::string::npos;
            if (f == std::string::npos || f + p.parts[k].size() > end) ok = false;
            else {
                args.push_back(s.substr(at, f - at));
                at = f + p.parts[k].size();
            }
        }
        if (!ok || at >= end) continue;
        args.push_back(s.substr(at, end - at));
        bool values = true;   // langfix: English words joined to the key's own are not a value ("the" in "{} cars")
        for (std::size_t k = 0; k < args.size() && k < p.joined.size(); ++k) values = values && (!p.joined[k] || value_like(args[k]));
        if (!values) continue;
        if (nested)
            for (std::size_t k = 0; k < args.size() && k < p.joined.size(); ++k)
                if (!p.joined[k] && (filled(args[k], nullptr) || reason_like(args[k]))) args[k] = translate_one(l, args[k], nullptr, true);
        std::string out = p.text;
        std::size_t put = 0;
        for (const std::string& arg : args) {
            const std::size_t ph = out.find("{}", put);
            if (ph == std::string::npos) break;
            out.replace(ph, 2, arg);
            put = ph + arg.size();
        }
        return out;
    }
    if (missing) missing->push_back(s);
    return s;
}
std::string translate_with(const Lookup& l, const std::string& text, std::vector<std::string>* missing = nullptr) {
    if (text.empty()) return text;
    if (Filled f; filled(text, &f)) return filled_text(l, f);   // langfix: a text fill() made, its sentences together
    if (l.exact.count(text)) return l.exact.at(text);
    // a `{}` entry for the whole text only when it is one sentence (no entry spans two: "Imported: {}" would otherwise
    // take a whole status line, its later sentences with it; langstatus)
    if (text.find(". ") == std::string::npos)
        if (const std::string whole = translate_one(l, text); whole != text) return whole;
    // a description: sentence by sentence (a sentence ends at ". ", not after "e.g." or "i.e."), each the table's or itself
    std::string out;
    std::size_t from = 0;
    while (from < text.size()) {
        std::size_t end = text.find(". ", from);
        while (end != std::string::npos && end >= 3 && (text.compare(end - 3, 3, "e.g") == 0 || text.compare(end - 3, 3, "i.e") == 0))
            end = text.find(". ", end + 2);
        end = end == std::string::npos ? text.size() : end + 1;
        // (jpdisc: a Japanese sentence ends with U+3002 and the next follows with no space)
        if (!out.empty() && !(out.size() >= 3 && out.compare(out.size() - 3, 3, "\xE3\x80\x82") == 0)) out += ' ';
        out += translate_one(l, text.substr(from, end - from), missing);
        from = end;
        while (from < text.size() && text[from] == ' ') ++from;
    }
    return out;
}

}  // namespace

std::string ui_language(const Settings& s, const Env& env) {
    for (const auto& l : env.languages)
        if (!s.language.empty() && l.first == s.language) return s.language;
    // jpui: else the disc's own language, the one the game shows then (a Japanese or European disc; the US disc: none)
    for (const auto& l : env.languages)
        if (!env.disc_language.empty() && l.first == env.disc_language) return env.disc_language;
    return {};
}

std::vector<std::string> translation_codes() {
    std::vector<std::string> o;
    for (const i18n::Table& t : i18n::kTables) o.push_back(t.code);
    return o;
}

std::string translate_text(const std::string& text, const std::string& language) {
    const Lookup* l = language.empty() ? nullptr : lookup_for(language);
    return l ? translate_with(*l, text) : text;
}

std::string translate_text(const std::string& text, const std::string& language, std::vector<std::string>* missing) {
    const Lookup* l = language.empty() ? nullptr : lookup_for(language);
    return l ? translate_with(*l, text, missing) : text;
}

std::string translate_reason(const std::string& text, const std::string& language) {
    const Lookup* l = language.empty() ? nullptr : lookup_for(language);
    if (!l) return text;
    if (const std::string whole = translate_one(*l, text, nullptr, true); whole != text) return whole;
    return translate_with(*l, text);
}

bool is_translation(const std::string& text, const std::string& language) {
    const Lookup* l = language.empty() ? nullptr : lookup_for(language, true);
    if (!l) return false;
    if (translate_one(*l, text) != text) return true;   // (whole: a pattern's translation with ". " inside, "21. Juni")
    std::vector<std::string> missing;
    translate_with(*l, text, &missing);
    if (missing.empty()) return true;
    {   // several sentences (". ", or Japanese's U+3002): each one a translation, or a part of one (a wrapped line spans two)
        std::vector<std::string> parts;
        for (std::size_t from = 0; from < text.size();) {
            const std::size_t a = text.find(". ", from), b = text.find("\xE3\x80\x82", from);
            std::size_t end = std::min(a == std::string::npos ? text.size() : a + 1, b == std::string::npos ? text.size() : b + 3);
            parts.push_back(text.substr(from, end - from));
            from = end;
            while (from < text.size() && text[from] == ' ') ++from;
        }
        if (parts.size() > 1)
            return std::all_of(parts.begin(), parts.end(), [&](const std::string& p) { return is_translation(p, language); });
    }
    // a part of one (a line of a wrapped text, a text cut with "...", a sentence split where the translation has ". ")
    std::string t = text;
    while (t.size() >= 3 && t.compare(t.size() - 3, 3, "...") == 0) t.resize(t.size() - 3);
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.size() < 2) return false;
    for (const i18n::Table& tab : i18n::kTables)
        if (language == tab.code)
            for (std::size_t k = 0; k < tab.count; ++k)
                if (std::string_view(tab.entries[k].text).find(t) != std::string_view::npos &&
                    std::string_view(tab.entries[k].en).find(t) == std::string_view::npos)
                    return true;
    return false;
}

std::string translate_format(const std::string& pattern, const std::vector<std::string>& args, const std::string& language) {
    return format_with(language.empty() ? nullptr : lookup_for(language), pattern, args);
}

std::string translate_format(const std::string& pattern, const std::string& arg, const std::string& language) {
    const Lookup* l = language.empty() ? nullptr : lookup_for(language);
    std::string out = pattern;
    if (l)
        if (const auto it = l->exact.find(pattern); it != l->exact.end()) out = it->second;
    if (l && out == pattern)   // the table keeps `{}` entries apart: the one whose key is this pattern
        for (const Lookup::Pattern& p : l->patterns)
            if (p.key == pattern) { out = p.text; break; }
    if (const std::size_t at = out.find("{}"); at != std::string::npos) out.replace(at, 2, arg);
    return out;
}

namespace {
void translate_into(Content& c, const Lookup& l, std::vector<std::string>* missing) {
    const auto tr = [&](std::string& s) { s = translate_with(l, s, missing); };
    for (Tab& t : c.tabs) {
        tr(t.label);
        for (Row& r : t.rows) {
            tr(r.label);
            // settingsui: the folder rows' value is the player's folder name (as it is; "None" is ours)
            const bool folder = (r.id == kActionChooseHdPack || r.id == kActionChooseMusic) && !(r.values.size() == 1 && r.values[0] == "None");
            if (!folder)
                for (std::string& v : r.values) tr(v);
            tr(r.level_text);
            tr(r.description);
        }
    }
    tr(c.popup);
    tr(c.title);
    tr(c.footer_keys);
    tr(c.footer_back);
    Content::Words& w = c.words;   // settingsui: the prompt bar
    for (std::string* x : {&w.move, &w.change, &w.choose, &w.close, &w.section, &w.rebind, &w.add, &w.remove, &w.reset, &w.click,
                           &w.wheel, &w.scroll, &w.right_click, &w.close_short, &w.hue, &w.shade, &w.fine, &w.accept, &w.cancel})
        tr(*x);
}
}  // namespace

void translate(Content& c, const std::string& language) {
    if (const Lookup* l = language.empty() ? nullptr : lookup_for(language)) translate_into(c, *l, nullptr);
}

std::vector<std::string> untranslated(Content c, const std::string& language) {
    std::vector<std::string> missing;
    if (const Lookup* l = lookup_for(language)) translate_into(c, *l, &missing);
    return missing;
}

std::vector<std::int32_t> paint_preset_colours() {   // paintsel
    std::vector<std::int32_t> v;
    for (const PaintPreset& p : kPaintPresets) v.push_back(std::int32_t(p.r << 16 | p.g << 8 | p.b));
    return v;
}

Content paint_panel_content(const Settings& s, int player) { return paint_panel_content(s, player, kLayerBody); }   // paintsel

// ---- paint2: the car's paint layers ----

PaintLayerRef paint_layer(Settings& s, int player, int layer) {
    const bool p2 = player == 1;
    PaintLayerRef r;
    switch (std::clamp(layer, 0, kPaintLayers - 1)) {
    case kLayerBody:
        r = p2 ? PaintLayerRef{&s.p2_car_paint, {&s.p2_paint_red, &s.p2_paint_green, &s.p2_paint_blue}}
               : PaintLayerRef{&s.car_paint, {&s.paint_red, &s.paint_green, &s.paint_blue}};
        break;
    case kLayerDecals:
        r = p2 ? PaintLayerRef{&s.p2_decal_paint, {&s.p2_decal_red, &s.p2_decal_green, &s.p2_decal_blue}}
               : PaintLayerRef{&s.decal_paint, {&s.decal_red, &s.decal_green, &s.decal_blue}};
        break;
    case kLayerWheels:
        r = p2 ? PaintLayerRef{&s.p2_wheel_paint, {&s.p2_wheel_red, &s.p2_wheel_green, &s.p2_wheel_blue}}
               : PaintLayerRef{&s.wheel_paint, {&s.wheel_red, &s.wheel_green, &s.wheel_blue}};
        break;
    default:
        r = p2 ? PaintLayerRef{&s.p2_flame_paint, {&s.p2_flame_red, &s.p2_flame_green, &s.p2_flame_blue}}
               : PaintLayerRef{&s.flame_paint, {&s.flame_red, &s.flame_green, &s.flame_blue}};
        break;
    }
    return r;
}

void paint_factory(Settings& s, int player) {
    for (int l = 0; l < kPaintLayers; ++l) *paint_layer(s, player, l).custom = 0;
    (player == 1 ? s.p2_car_decals : s.car_decals) = true;
}

void rgb_to_hsv(const int rgb[3], float& h, float& s, float& v) {
    const float r = float(std::clamp(rgb[0], 0, 255)) / 255.0f, g = float(std::clamp(rgb[1], 0, 255)) / 255.0f,
                b = float(std::clamp(rgb[2], 0, 255)) / 255.0f;
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    v = mx;
    s = mx > 0.0f ? d / mx : 0.0f;
    if (d <= 0.0f) { h = 0.0f; return; }
    if (mx == r) h = 60.0f * std::fmod((g - b) / d + 6.0f, 6.0f);
    else if (mx == g) h = 60.0f * ((b - r) / d + 2.0f);
    else h = 60.0f * ((r - g) / d + 4.0f);
}

void hsv_to_rgb(float h, float s, float v, int rgb[3]) {
    h = std::fmod(std::fmod(h, 360.0f) + 360.0f, 360.0f);
    s = std::clamp(s, 0.0f, 1.0f);
    v = std::clamp(v, 0.0f, 1.0f);
    const float c = v * s, x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    const float o[3] = {r + m, g + m, b + m};
    for (int k = 0; k < 3; ++k) rgb[k] = std::clamp(int(std::lround(o[k] * 255.0f)), 0, 255);
}

void ColourPicker::open(const int rgb[3]) {
    for (int k = 0; k < 3; ++k) rgb_[k] = saved_[k] = std::clamp(rgb[k], 0, 255);
    rgb_to_hsv(rgb_, h_, s_, v_);
    on_ = true;
    fine_ = false;
    was_fine_ = was_accept_ = was_cancel_ = true;   // the press that opened it acts only after its release
}

ColourPicker::Result ColourPicker::step(const PickerInput& in) {
    if (!on_) return Result::kNone;
    const bool fine = in.fine && !was_fine_, accept = in.accept && !was_accept_, cancel = in.cancel && !was_cancel_;
    was_fine_ = in.fine;
    was_accept_ = in.accept;
    was_cancel_ = in.cancel;
    if (cancel) {
        on_ = false;
        for (int k = 0; k < 3; ++k) rgb_[k] = saved_[k];
        return Result::kCancelled;
    }
    if (accept) {
        on_ = false;
        return Result::kAccepted;
    }
    if (fine) fine_ = !fine_;
    const float dt = std::clamp(in.seconds, 0.0f, 0.1f), k = fine_ ? 0.25f : 1.0f;
    const float h0 = h_, s0 = s_, v0 = v_;
    s_ = std::clamp(s_ + dt * 0.8f * k * float(int(in.right) - int(in.left)), 0.0f, 1.0f);
    v_ = std::clamp(v_ + dt * 0.8f * k * float(int(in.up) - int(in.down)), 0.0f, 1.0f);
    h_ = std::fmod(h_ + dt * 180.0f * k * float(int(in.hue_up) - int(in.hue_down)) + 360.0f, 360.0f);
    if (in.pointer && in.pointer_held) {   // the square or the bar where the pointer is held
        const float x = (*in.pointer)[0], y = (*in.pointer)[1];
        const auto inside = [&](const float (&b)[4]) { return b[2] > 0 && x >= b[0] && x <= b[0] + b[2] && y >= b[1] && y <= b[1] + b[3]; };
        if (inside(in.sq)) {
            s_ = std::clamp((x - in.sq[0]) / in.sq[2], 0.0f, 1.0f);
            v_ = std::clamp(1.0f - (y - in.sq[1]) / in.sq[3], 0.0f, 1.0f);
        } else if (inside(in.bar)) {
            h_ = std::clamp((y - in.bar[1]) / in.bar[3], 0.0f, 0.9999f) * 360.0f;   // (a vertical bar: red at the top)
        }
    }
    if (h_ == h0 && s_ == s0 && v_ == v0) return Result::kNone;
    int o[3];
    hsv_to_rgb(h_, s_, v_, o);
    const bool moved = o[0] != rgb_[0] || o[1] != rgb_[1] || o[2] != rgb_[2];
    for (int c = 0; c < 3; ++c) rgb_[c] = o[c];
    return moved ? Result::kChanged : Result::kNone;
}


Content paint_panel_content(const Settings& s, int player, int layer, const Content::Picker& picker) {   // paint2
    const bool p2 = player == 1;
    layer = std::clamp(layer, 0, kPaintLayers - 1);
    Settings& sm = const_cast<Settings&>(s);   // (read only here)
    const PaintLayerRef L = paint_layer(sm, player, layer);
    const bool custom = *L.custom == 1;
    Content c;
    c.title = p2 ? "PLAYER 2 CAR PAINT" : "CAR PAINT";
    c.picker = picker;
    Tab t{"CAR", {}};
    t.rows.push_back(choice(kRowPaintLayer, "LAYER", {kLayerNames[0], kLayerNames[1], kLayerNames[2], kLayerNames[3]}, std::size_t(layer),
                            "Which part of the car the rows below colour: the body, its decals (logos, numbers and stripes), the "
                            "wheels' rims or the boost glow. One colour of each for all your cars."));
    t.rows.push_back(layer_colour_row(s, player, layer, kRowLayerColour + 4u * std::uint32_t(player) + std::uint32_t(layer), "COLOUR",
                                      "Game: the game's own colour. A ready colour, or Custom: the colour of the rows below."));
    {
        char hex[16];
        std::snprintf(hex, sizeof hex, "#%02X%02X%02X", *L.rgb[0], *L.rgb[1], *L.rgb[2]);
        Row pick = note(kActionPaintPicker, "COLOUR PICKER", hex,
                        "Any colour: the square sets how strong and how bright it is, the bar its hue (L1 / R1). CONFIRM keeps it, "
                        "BACK puts the colour before back.");
        pick.disabled = false;
        pick.swatch = (*L.rgb[0] & 255) << 16 | (*L.rgb[1] & 255) << 8 | (*L.rgb[2] & 255);
        t.rows.push_back(pick);
    }
    {
        const char* const names[3] = {"PAINT RED", "PAINT GREEN", "PAINT BLUE"};
        std::int32_t rgb = 0;
        for (int k = 0; k < 3; ++k) rgb = rgb << 8 | std::clamp(*L.rgb[k], 0, 255);
        for (int k = 0; k < 3; ++k) {
            const int v = std::clamp(*L.rgb[k], 0, 255);
            Row r = slider(kRowLayerRgb + 3u * (4u * std::uint32_t(player) + std::uint32_t(layer)) + std::uint32_t(k), names[k], kPaintLevels,
                           std::size_t((v + kPaintStep / 2) / kPaintStep), std::to_string(v),
                           "The custom paint's colour, 0 to 255 for each of red, green and blue.");
            r.disabled = !custom;
            r.swatch = rgb;
            t.rows.push_back(r);
        }
    }
    const Content all = build_content(s, Env{});
    for (const std::uint32_t id : {std::uint32_t(kRowPaintFinish), p2 ? std::uint32_t(kRowP2Decals) : std::uint32_t(kRowDecals)})
        for (const Tab& tab : all.tabs)
            for (const Row& r : tab.rows)
                if (r.id == id && r.kind != RowKind::kSection) {
                    Row o = r;
                    if (p2 && o.label.rfind("P2 ", 0) == 0) o.label = o.label.substr(3);
                    t.rows.push_back(std::move(o));
                }
    Row factory = note(kActionPaintFactory + std::uint32_t(p2 ? 1 : 0), "FACTORY COLOURS", "Reset",
                       "Every layer back to the game's colours, and the decals on.");
    factory.disabled = false;
    t.rows.push_back(factory);
    c.tabs.push_back(std::move(t));
    return c;
}

// ---- nextstart: the rows read at the game's start, the question box, the pending marker ----

bool next_start_row(std::uint32_t id) {
    switch (id) {
    case kRowLatency: case kRowLead: case kRowFlight: case kRowMsaa: case kRowFilter: case kRowGraphicsApi:
    case kRowHd: case kRowXboxTextures: case kRowHdMemory: case kActionChooseHdPack:
    case kRowLanguage: case kRowDjVoice: case kRowRecordReplays: case kRowRaceReplay: case kRowBootTo: case kRowDeveloperMods:
    case kRowSaveFile:
    case kRowExtraCustomCars: case kRowExtraBetaCars:   // extras: the extra cars are added to the game's list at the start
        return true;
    default:
        return false;
    }
}

namespace {
// The shown value of each next-start row of `c` (a choice / toggle: its value's text; a note: its one text)
std::vector<std::pair<const Row*, std::string>> next_start_values(const Content& c) {
    std::vector<std::pair<const Row*, std::string>> out;
    for (const Tab& t : c.tabs)
        for (const Row& r : t.rows)
            if (next_start_row(r.id) && !r.values.empty()) out.emplace_back(&r, r.values[std::min(r.value, r.values.size() - 1)]);
    return out;
}
}  // namespace

std::vector<PendingChange> next_start_changes(const Settings& from, const Env& env_from, const Settings& to, const Env& env_to) {
    const Content a = build_content(from, env_from), b = build_content(to, env_to);
    const auto va = next_start_values(a), vb = next_start_values(b);
    std::vector<PendingChange> out;
    for (const auto& [row, now] : vb)
        for (const auto& [old_row, then] : va)
            if (old_row->id == row->id) {
                if (then != now) out.push_back({row->id, row->label, then, now});
                break;
            }
    return out;
}

void revert_next_start(Settings& s, const Settings& from) {
    s.latency = from.latency;
    s.lead = from.lead;
    s.frames_in_flight = from.frames_in_flight;
    s.msaa = from.msaa;
    s.filter = from.filter;
    s.graphics_api = from.graphics_api;
    s.hd_textures = from.hd_textures;
    s.xbox_textures = from.xbox_textures;
    s.hd_texture_memory = from.hd_texture_memory;
    s.hd_pack_dir = from.hd_pack_dir;
    s.language = from.language;
    s.voices = from.voices;
    s.record_replays = from.record_replays;
    s.replays = from.replays;
    s.boot_to = from.boot_to;
    s.developer_mods = from.developer_mods;
    s.extra_custom_cars = from.extra_custom_cars;   // (readfix: the extras' next-start rows too)
    s.extra_beta_cars = from.extra_beta_cars;
    // (TRIGGER RUMBLE applies at once since 1.6.0, Windows too: not a next-start row, so REVERT leaves it as set)
}

Content restart_ask_content(const std::vector<PendingChange>& changes, bool in_race, bool can_restart) {
    Content c;
    c.title = "APPLIES AT THE NEXT START";
    c.title_menu_face = true;   // (the heading face has no X, nor the translations' accents)
    Tab t{"RESTART", {}};
    for (std::size_t k = 0; k < changes.size(); ++k) {   // section rows: shown, never focused (the focus starts on KEEP)
        Row r = section(kRowAskChange, changes[k].label + ": " + changes[k].before + "  >  " + changes[k].after);
        t.rows.push_back(std::move(r));
    }
    const auto choice_row = [&](std::uint32_t id, const char* label, const char* value, std::string desc) {
        Row r = note(id, label, value, std::move(desc));
        r.disabled = false;
        t.rows.push_back(std::move(r));
    };
    // KEEP first: the box's default, so a stray confirm never restarts (a race in progress)
    choice_row(kActionAskKeep, "KEEP", "Next start", "Saved: the game uses it from its next start.");
    if (can_restart) {
        std::string restart = "Saved, then the game closes and starts again at the title screen, the change in use.";
        if (in_race) restart += " The race in progress ends.";
        choice_row(kActionAskRestart, "APPLY AND RESTART", "Restart", restart);
    }
    choice_row(kActionAskRevert, "REVERT", "Undo", "These settings go back to what they were when the page opened.");
    c.tabs.push_back(std::move(t));
    c.footer_back = "BACK  KEEP";
    c.words.close = c.words.close_short = "KEEP";   // (the prompt bar: Back keeps)
    return c;
}

void mark_pending(Content& c, const Settings& started, const Env& env_started, const std::string& language) {
    const Content then = build_content(started, env_started);
    const auto was = next_start_values(then);
    const std::string note_text = translate_text("Changed: applies at the next start.", language);
    for (Tab& t : c.tabs)
        for (Row& r : t.rows) {
            if (!next_start_row(r.id) || r.values.empty()) continue;
            for (const auto& [row, value] : was)
                if (row->id == r.id) {
                    const std::size_t at = std::min(r.value, r.values.size() - 1);
                    // (the untranslated text compared: `then` is in English, `c` translated, so the index for choices)
                    const bool differs = r.kind == RowKind::kAction ? translate_text(value, language) != r.values[at]
                                                                   : row->value != r.value;
                    if (differs) {
                        r.values[at] += " *";
                        r.description = note_text + " " + r.description;
                    }
                    break;
                }
        }
}

bool rival_edit(Settings& s, const Env& env, const Edit& e) {   // chooserivals
    if (e.id < kRowRivalCarFirst || e.id >= kRowRivalCarFirst + std::uint32_t(kChosenRivalSlots)) return false;
    const std::vector<int> allowed = rival_cars_listed(env);
    int* const cars[5] = {&s.rival1_car, &s.rival2_car, &s.rival3_car, &s.rival4_car, &s.rival5_car};
    *cars[e.id - kRowRivalCarFirst] = e.value == 0 || e.value > allowed.size() ? -1 : allowed[e.value - 1];
    return true;
}

bool language_edit(Settings& s, const Env& env, const Edit& e, std::string* ask) {
    if (e.action || e.id != kRowLanguage) return false;
    const std::size_t base = env.disc_language.empty() ? 1 : 0;   // eudisc: no "English" first on a European disc
    if (e.value >= base + env.languages.size()) {   // langask: one that is not imported -- the host asks; nothing changes yet
        const std::size_t k = e.value - base - env.languages.size();
        if (ask && k < env.languages_missing.size()) *ask = env.languages_missing[k].first;
        return true;
    }
    s.language = e.value < base ? std::string() : env.languages[e.value - base].first;
    return true;
}

namespace {
const char* language_english_name(const std::string& code) {
    return code == "FR" ? "French" : code == "GE" ? "German" : code == "IT" ? "Italian" : code == "SP" ? "Spanish" : code == "DU" ? "Dutch"
         : code == "SW" ? "Swedish" : code == "EN" ? "UK English" : "English";
}
}  // namespace

std::string language_ask_text(const std::string& code, const std::string& ui) {
    // whole sentences, so that translate_format finds each one (i18n.h); the language's name in the UI language
    // eudisc: the disc that has it -- French, German, Italian: SLES-52585; Spanish, Dutch, Swedish: SLES-52584; English
    // (asked for on a European disc, which has no US text): the US disc, or SLES-52584's UK English
    const std::string name = translate_text(language_english_name(code), ui);
    const char* disc = code == "FR" || code == "GE" || code == "IT" ? "{} needs the European Burnout 3 disc with French, German and Italian (SLES-52585)."
                       : code == "EN" ? "{} needs the US Burnout 3 disc, or the European one with English, Spanish, Dutch and Swedish (SLES-52584)."
                                      : "{} needs the European Burnout 3 disc with English, Spanish, Dutch and Swedish (SLES-52584).";
    return translate_format(disc, name, ui) + " " + translate_format("Import it to play in {}.", name, ui);
}

Content language_ask_content(const std::string& code, const std::string& ui) {
    Content c;
    c.title = "LANGUAGE";
    c.title_menu_face = true;
    Tab t{"LANGUAGE", {}};
    t.rows.push_back(section(kRowAskChange, language_ask_text(code, ui)));   // (shown, never focused)
    const auto choice_row = [&](std::uint32_t id, const char* label, const char* value, std::string desc) {
        Row r = note(id, label, value, std::move(desc));
        r.disabled = false;
        t.rows.push_back(std::move(r));
    };
    choice_row(kActionLangAskImport, "IMPORT LANGUAGES", "Choose disc",
               "Choose a European disc image (or its folder) of Burnout 3: Takedown: its languages are copied to this PC (two small files each); the disc is not needed afterwards.");
    choice_row(kActionLangAskCancel, "CANCEL", "Back", "The language stays as it is.");
    c.tabs.push_back(std::move(t));
    c.footer_back = "BACK  CANCEL";
    c.words.close = c.words.close_short = "CANCEL";
    return c;
}

bool apply_edit(Settings& s, const Edit& e) {
    const std::size_t v = e.value;
    if (e.id >= kRowLayerColour && e.id < kRowLayerColour + 8u && !e.action) {   // paint2: a layer's COLOUR (Game, ready, Custom)
        const int player = int(e.id - kRowLayerColour) / 4, layer = int(e.id - kRowLayerColour) % 4;
        const PaintLayerRef L = paint_layer(s, player, layer);
        if (v == 0) {
            *L.custom = 0;
        } else if (v - 1 < kPaintPresetCount) {
            const PaintPreset& p = kPaintPresets[v - 1];
            *L.rgb[0] = p.r;
            *L.rgb[1] = p.g;
            *L.rgb[2] = p.b;
            *L.custom = 1;
        } else {
            *L.custom = 1;   // Custom: the colour as it is
        }
        return true;
    }
    if (e.id >= kRowLayerRgb && e.id < kRowLayerRgb + 24u && !e.action) {   // paint2: a layer's RED / GREEN / BLUE
        const int n = int(e.id - kRowLayerRgb), player = n / 12, layer = (n / 3) % 4, ch = n % 3;
        *paint_layer(s, player, layer).rgb[ch] = int(std::min(v, kPaintLevels - 1)) * kPaintStep;
        return true;
    }
    switch (e.id) {
    case kRowPreset: if (v < std::size(kPresets)) s = with_preset(s, kPresets[v]); return true;
    case kRowFullscreen: s.fullscreen = v != 0; return true;
    case kRowVsync: s.vsync = v != 0; return true;
    case kRowFrameCap: {   // settingsui: the list the row showed (frame_caps: the ini's own value among the page's)
        const std::vector<int> caps = frame_caps(s.frame_cap);
        if (v < caps.size()) s.frame_cap = caps[v];
        return true;
    }
    case kRowInterp: s.interpolation = v != 0; return true;
    case kRowHud: s.hud_wide = v != 0; return true;
    case kRowHudFilter: s.hud_filter = int(std::min<std::size_t>(v, 1)); return true;   // issue #24
    case kRowFeLayout: s.fe_layout = int(std::min<std::size_t>(v, 2)); return true;
    case kRowMovieFill: s.movie_fill = v != 0; return true;
    case kRowSplitLayout: s.split_layout = v ? 1 : 0; return true;   // splitlayout1
    case kRowPauseUnfocused: s.pause_unfocused = v != 0; return true;
    case kRowFastLoading: s.fast_loading = v != 0; return true;   // fastload1
    case kRowLatency: s.latency = int(std::min<std::size_t>(v, 3)); return true;
    case kRowLead: s.lead = v == 0 ? -1 : int(std::min<std::size_t>(v, 5) - 1) * 25; return true;
    case kRowFlight: s.frames_in_flight = v == 0 ? -1 : int(std::min<std::size_t>(v, 3)); return true;
    case kRowMsaa: if (v < std::size(kMsaa)) s.msaa = kMsaa[v]; return true;
    case kRowFilter: if (v <= std::size_t(Filter::kAniso16)) s.filter = static_cast<Filter>(v); return true;
    case kRowRenderScale: if (v < std::size(kRenderScales)) s.render_scale = kRenderScales[v]; return true;   // effects2
    case kRowUpscaling: s.upscaling = v ? 1 : 0; return true;   // 1.1
    case kRowDither: s.dither = v != 0; return true;   // perf1
    case kRowPs2Output: s.ps2_output = v != 0; return true;   // ps2out
    case kRowPs2TextureLod: s.ps2_texture_lod = v != 0; return true;   // texlod
    case kRowPs2ReflectionMap: s.ps2_reflection_map = v != 0; return true;   // spheremap
    case kRowGraphicsApi: if (v > 2) return false; s.graphics_api = int(v); return true;   // d3d12
    case kRowHd: s.hd_textures = v != 0; return true;
    case kRowXboxTextures: s.xbox_textures = v != 0; return true;   // xboximport
    case kRowHdMemory: s.hd_texture_memory = int(std::min<std::size_t>(v, 2)); return true;   // texpack
    case kRowCarDetail: s.car_detail_highest = v != 0; return true;
    case kRowCarReflect: s.car_reflections = int(std::min<std::size_t>(v, 2)); return true;   // reflect1
    case kRowReflectDistance: s.reflect_distance = int(std::min<std::size_t>(v, 2)); return true;   // reflect2
    case kRowReflectDetail: s.reflect_detail = int(std::min<std::size_t>(v, 2)); return true;
    case kRowReflectUpdate: s.reflect_update = int(std::min<std::size_t>(v, 1)); return true;
    case kRowReflectResolution: s.reflect_resolution = int(std::min<std::size_t>(v, 1)); return true;
    case kRowShadows: s.shadows = v != 0; return true;
    case kRowSkids: s.skid_marks = v != 0; return true;
    case kRowSpecular: s.specular = v != 0; return true;
    case kRowSun: s.sun = v != 0; return true;
    case kRowCoronas: s.coronas = v != 0; return true;
    case kRowWholeTrack: s.whole_track = v != 0; return true;
    case kRowTrafficDistance: s.traffic_distance = int(std::min<std::size_t>(v, 1)); return true;   // trafficfar
    case kRowBlur: s.motion_blur = v != 0; return true;
    case kRowRadial: s.radial_blur = int(std::min<std::size_t>(v, 10)) * 10; return true;
    case kRowBloom: s.bloom = v != 0; return true;
    case kRowBloomLevel: s.bloom = v != 0; if (v != 0) s.bloom_level = int(std::min<std::size_t>(v, 2)); return true;   // bloom2
    case kRowPost: s.post_pc = v != 0; return true;
    case kRowSparks: s.sparks = int(std::min<std::size_t>(v, 3)); return true;
    case kRowScrapes: s.scrapes = v != 0; return true;
    case kRowPopcorn: s.popcorn = int(std::min<std::size_t>(v, 3)); return true;
    case kRowBatterySaver: s.battery_saver = v != 0; return true;
    case kRowHdr: s.hdr = v != 0; return true;   // hdr (GitHub #44)
    case kRowHdrPaperWhite: s.hdr_paper_white = v == 0 ? 0 : std::min(kHdrPaperMin + int(v - 1) * kHdrPaperStep, kHdrPaperMax); return true;
    case kRowHdrPeak:
        if (v < std::size(kHdrPeaks)) s.hdr_peak = kHdrPeaks[v];   // (past the list: the hand-written value, kept)
        return true;
    case kRowHdrHighlights: s.hdr_highlights = v != 0 ? 1 : 0; return true;
    case kRowDamage: s.damage = v != 0; return true;
    case kRowGlass: s.glass_damage = v != 0; return true;
    case kRowExtraParticles: s.extra_particles = v != 0; return true;   // extraparticles
    case kRowFov: s.fov = fov_of_level(v); return true;
    case kRowFovCorrection: s.fov_correction = v != 0; return true;
    case kRowCameraDistance: s.camera_distance = int(std::min<std::size_t>(v, 6) + 9) * 10; return true;   // 1.1
    case kRowCameraHeight: s.camera_height = int(std::min<std::size_t>(v, 4)) * 25; return true;
    case kRowCarPaint: s.car_paint = v ? 1 : 0; return true;   // carpaint
    case kRowPaintRed: s.paint_red = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowPaintGreen: s.paint_green = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowPaintBlue: s.paint_blue = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowDecals: s.car_decals = v != 0; return true;
    case kRowPaintFinish: s.paint_finish = int(std::min<std::size_t>(v, 3)); return true;   // padpaint (options3: 3 chrome)
    case kRowP2Paint: s.p2_car_paint = v ? 1 : 0; return true;
    case kRowP2Red: s.p2_paint_red = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowP2Green: s.p2_paint_green = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowP2Blue: s.p2_paint_blue = int(std::min(v, kPaintLevels - 1)) * kPaintStep; return true;
    case kRowP2Decals: s.p2_car_decals = v != 0; return true;
    case kRowRivalPaint: s.rival_paint = int(std::min<std::size_t>(v, 2)); return true;   // gh35 (rivalpercar: 2 Per car)
    case kRowNemesis: s.nemesis = v != 0; return true;   // nemesis
    case kRowRivalPaintFirst: case kRowRivalPaintFirst + 1: case kRowRivalPaintFirst + 2: case kRowRivalPaintFirst + 3:
    case kRowRivalPaintFirst + 4: {   // chooserivals
        int* const paints[5] = {&s.rival1_paint, &s.rival2_paint, &s.rival3_paint, &s.rival4_paint, &s.rival5_paint};
        *paints[e.id - kRowRivalPaintFirst] = int(std::min<std::size_t>(v, s.eight_colours ? 8 : 6)) - 1;   // (eightcol: 1-8)
        return true;
    }
    case kRowRivalExtraPaints: s.rival_extra_paints = int(std::min<std::size_t>(v, 2)); return true;   // rivalpaints
    case kRowEightColours: s.eight_colours = v ? 1 : 0; return true;   // eightcol
    case kRowWorldTourRivalColours: s.world_tour_rival_colours = int(std::min<std::size_t>(v, 2)); return true;   // wtcolours
    case kActionPaintFactory:       // paint2: FACTORY COLOURS (player 1, 2)
    case kActionPaintFactory + 1:
        if (!e.action) return false;
        paint_factory(s, int(e.id - kActionPaintFactory));
        return true;
    case kRowPaintPreset:   // settingsui: a ready colour (Custom: the colour as it is) and the custom paint on
    case kRowP2PaintPreset:
        if (v < kPaintPresetCount) {
            const PaintPreset& p = kPaintPresets[v];
            const bool p2 = e.id == kRowP2PaintPreset;
            (p2 ? s.p2_paint_red : s.paint_red) = p.r;
            (p2 ? s.p2_paint_green : s.paint_green) = p.g;
            (p2 ? s.p2_paint_blue : s.paint_blue) = p.b;
            (p2 ? s.p2_car_paint : s.car_paint) = 1;
        }
        return true;
    case kRowTimeOfDay: s.time_of_day = v ? 1 : 0; return true;   // night
    case kRowMoon: s.moon = v != 0; return true;
    case kRowSurfaceDetail: s.surface_detail = v != 0; return true;
    case kRowAmbientOcclusion: s.ambient_occlusion = v != 0; return true;
    case kRowSunShadows: s.sun_shadows = v != 0; return true;   // sunshadow
    case kRowPropShadows: s.prop_shadows = v != 0; return true;   // propshadow1
    case kRowTunnelLights: s.tunnel_lights = int(std::min<std::size_t>(v, 2)); return true;   // nightfix, xboxglow
    case kRowRoadArrows: s.road_arrows = v != 0 ? 1 : 0; return true;   // arrowglow
    case kRowWindowLight: s.window_light = int(std::min<std::size_t>(v, 4)); return true;   // windowtint
    case kRowRoadReflections: s.road_reflections = int(std::min<std::size_t>(v, 2)); return true;   // roadrefl
    case kRowLampShadows: s.lamp_shadows = int(std::min<std::size_t>(v, 2)); return true;   // nightshadow
    case kRowHeadlightBeams: s.headlight_beams = int(std::min<std::size_t>(v, 1)); return true;   // headbeam
    case kRowLampHaze: s.lamp_haze = int(std::min<std::size_t>(v, 2)); return true;   // lamphaze
    case kRowWeather: s.weather = v != 0 ? 1 : 0; return true;   // weather
    case kRowRainVolume: s.rain_volume = int(std::min<std::size_t>(v, 20)) * 10; return true;   // weather (a slider of 21 steps: 0..200 %)
    case kRowFps: s.fps_view = int(std::min<std::size_t>(v, 3)); return true;   // fpsoverlay2
    case kRowFpsCorner: s.fps_corner = int(std::min<std::size_t>(v, 3)); return true;
    case kRowSkipHint: s.skip_hint = v != 0; return true;   // mac5
    case kRowSpeedUnits: s.speed_units = v ? 1 : 0; return true;   // units1
    case kRowRpmMeter: s.rpm_meter = v != 0; return true;             // hudmods
    case kRowBoostMessages: s.boost_messages = v != 0 ? 1 : 0; return true;   // issue #43
    case kRowPopups: s.popups = v != 0 ? 1 : 0; return true;
    case kRowDjSingleEvent: s.dj_single_event = v != 0; return true;          // issue #42
    case kRowDjTiming: if (v < 2) s.dj_timing = int(v); return true;          // issue #20 (2 Never: the host's)
    case kRowBoostShake: s.boost_shake = v != 0; return true;         // hudmods
    case kRowTakedownPitch: s.takedown_pitch = v != 0; return true;   // hudmods
    case kRowBoostMusic: s.boost_music = v != 0; return true;         // boostmusic
    case kRowDateFormat: s.date_format = v ? 1 : 0; return true;   // mac5
    case kRowPhotoRow: s.photo_row = v != 0; return true;   // photorow1
    case kRowSettingsBack: s.settings_back_keeps = v == 0; return true;   // settingsback (0 Keep changes, 1 Cancel)
    case kRowLauncherAtStart: s.launcher_at_start = v != 0; return true;   // launchskip1
    case kRowPlaylistMode: s.playlist_mode = int(std::min<std::size_t>(v, 2)); return true;   // custom soundtrack
    case kRowOtherMusicApps: s.other_music_apps = v ? 1 : 0; return true;   // nowplaying1
    case kRowSplitMusic: s.split_music = v != 0; return true;   // splitmusic
    case kRowIntroMusic: s.intro_music = v != 0; return true;
    case kRowCustomMusicVolume: s.custom_music_volume = int(std::min<std::size_t>(v, 20)) * 10; return true;   // musicvol1
    case kRowSoundOutput: s.sound_output = int(std::min<std::size_t>(v, 2)); return true;   // audioq; soundc C6a: 2 Enhanced
    case kRowCustomMusicLoudness: s.custom_music_loudness = v ? 1 : 0; return true;   // musicloud
    case kRowFlashes: s.screen_flashes = v ? 1 : 0; return true;   // accessibility
    case kRowHudColour: s.hud_colour_filter = int(std::min<std::size_t>(v, 3)); return true;
    case kRowBoostMode: s.boost_mode = v ? 1 : 0; return true;
    case kRowHudSize: s.hud_size = int(std::min<std::size_t>(v, 3)); return true;   // textsize1
    case kRowGhost: s.ghost = v ? 1 : 0; return true;   // ghost1
    case kRowMirrorMode: s.mirror_mode = v != 0; return true;           // gameopts
    case kRowCrashbreakerAll: s.crashbreaker_all = v != 0; s.crashbreaker_full = v == 2; return true;   // (gamemods1: Full)
    case kRowCrashbreakerCars: s.crashbreaker_cars = int(std::min<std::size_t>(v, 3)); return true;
    case kRowPartyCrazyAi: s.party_crazy_ai = int(std::min<std::size_t>(v, 3)); return true;   // party1
    case kRowPartyMoonJump: s.party_moon_jump = int(std::min<std::size_t>(v, 3)); return true;
    case kRowPartyCrash: s.party_crash = v != 0; return true;
    case kRowPartyAiDriver: s.party_ai_driver = v != 0; return true;
    case kRowPartyKamikaze: s.party_kamikaze = v != 0; return true;
    case kRowPartyTukTuks: s.party_tuk_tuks = v != 0; return true;
    case kRowSpeedrunTimer: s.speedrun_timer = int(std::min<std::size_t>(v, 2)); return true;   // speedrun1
    case kRowRaceReplay: s.replays = v != 0 ? 1 : 0; return true;   // replayview
    case kRowInstantRestart: s.instant_restart = v ? 1 : 0; return true;
    case kRowTrafficCheck: s.traffic_check = int(std::min<std::size_t>(v, 2)); return true;   // trafficcheck
    case kRowAchievementPopups: s.achievement_popups = v != 0; return true;   // records5
    case kRowPartyModesCount: s.party_modes_count = v != 0; return true;      // achl10n
    case kRowUnlockEverything: s.unlock_everything = v != 0; return true;     // unlockall
    case kRowTrackShowroom: s.track_showroom = v != 0; return true;           // trackroom
    case kRowWreckContact: s.wreck_contact = int(std::min<std::size_t>(v, 1)); return true;   // wreckcontact
    case kRowNemesisAggression: s.nemesis_aggression = v != 0; return true;   // nemesisagg
    case kRowAiCatchup: s.ai_catchup = v != 0 ? 1 : 0; return true;   // aiopts
    case kRowRivalAggression: if (v < std::size(kAggrOrder)) s.rival_aggression = kAggrOrder[v]; return true;
    case kRowRivalFights: if (v < std::size(kFightsOrder)) s.rival_fights = kFightsOrder[v]; return true;
    case kRowTrafficManners: if (v < std::size(kMannersOrder)) s.traffic_manners = kMannersOrder[v]; return true;
    case kRowCrashMass: s.crash_mass = int(std::min<std::size_t>(v, 1)); return true;   // trafficboom
    case kRowTrafficExplosions: s.traffic_explosions = int(std::min<std::size_t>(v, 3)); return true;
    case kRowExplosionRivals: s.explosion_rivals = int(std::min<std::size_t>(v, 2)); return true;
    case kRowCrashbreakerTiers: s.crashbreaker_tiers = v != 0; return true;
    case kRowRumble: s.rumble = v ? 1 : 0; return true;   // rumble1
    case kRowRumbleStrength: s.rumble_strength = int(std::min<std::size_t>(v, 9) + 1) * 10; return true;
    case kRowRumbleTriggers: s.rumble_triggers = v != 0; return true;
    case kRowAnalogPedals: s.analog_pedals = v != 0; return true;   // 1.0.1
    case kRowStickDeadZone: s.stick_dead_zone = int(std::min<std::size_t>(v, 25)) * 2; return true;   // deadzone
    case kRowAdaptiveTriggers: s.adaptive_triggers = v ? 1 : 0; return true;   // pad1
    case kRowAdaptiveStrength: s.adaptive_triggers_strength = int(std::min<std::size_t>(v, 9) + 1) * 10; return true;
    case kRowSaveScreens: s.hide_save_screens = v == 0; return true;   // autosave1 (Hide, Show)
    case kRowBootTo: s.boot_to = int(std::min<std::size_t>(v, 4)); return true;   // gamemods1
    case kRowIdlePause: s.idle_pause = v == 0; return true;   // extras: NO IDLE PAUSE (On: the change)
    case kRowLongEventEnd: s.long_event_end = v == 0; return true;   // extras: NO EVENT TIME LIMIT (On: the change)
    case kRowExtraCustomCars: s.extra_custom_cars = v != 0 ? 1 : 0; return true;   // extras
    case kRowNightWorldTour: s.night_world_tour = int(std::min<std::size_t>(v, 2)); return true;
    case kRowWorldTourTraffic: s.world_tour_traffic = int(std::min<std::size_t>(v, 6)); return true;   // wttraffic
    case kRowWorldTourTrafficCheck: s.world_tour_traffic_check = int(std::min<std::size_t>(v, 2)); return true;
    case kRowRainWorldTour: s.rain_world_tour = int(std::min<std::size_t>(v, 2)); return true;
    case kRowRainStrength: s.rain_strength = int(std::min<std::size_t>(v, 2)); return true;   // rainwet
    case kRowExtraBetaCars: s.extra_beta_cars = v != 0 ? 1 : 0; return true;
    case kRowExtraEliminator: case kRowExtraMoreRivals: case kRowExtraTraffic: case kRowExtraLaps: case kRowExtraTimedElimination:
    case kRowExtraRoadRageRivals: case kRowExtraNight: case kRowExtraRain:
    case kRowExtraTransmission: case kRowExtraStart: case kRowExtraRivalStyle: case kRowExtraBurnoutPoints: case kRowExtraTimeLimit:
    case kRowExtraTrafficPattern: case kRowExtraRivalsCars: case kRowExtraTrafficCheck: case kRowExtraHeavyweights:
    case kRowExtraTrafficSeries: case kRowExtraCarViewer: case kRowExtraWorldTourCars: case kRowExtrasCount: case kRowExtraCustomRivals:
    case kRowExtraCustomInSeries: case kRowExtraMixedTraffic:
        *extra_row_field(s, e.id) = v != 0;
        return true;
    case kRowSeriesShoulders: s.series_shoulders = v ? 1 : 0; return true;   // carsel1
    case kRowCarStats: s.car_stats = v ? 1 : 0; return true;                 // carstats1
    case kRowHeadlightDamage: s.headlight_damage = int(std::min<std::size_t>(v, 1)); return true;   // gh37
    case kRowTurnSignals: s.turn_signals = v ? 1 : 0; return true;           // blinkers1
    case kRowRoadRageParts: s.road_rage_parts = v ? 1 : 0; return true;      // rrparts1
    case kRowGarageCamera: s.garage_camera = v != 0; return true;   // garagecam1
    case kRowOrbitCamera: s.orbit_camera = v != 0; return true;     // orbitcam1
    case kRowBonnetCamera: s.bonnet_camera = v != 0; return true;   // incar
    case kRowRearMirror: s.rear_mirror = int(std::min<std::size_t>(v, 2)); return true;
    case kRowOrbitStyle: s.orbit_style = int(std::min<std::size_t>(v, 1)); return true;   // orbitcam2
    case kRowOrbitReturn: s.orbit_return = int(std::min<std::size_t>(v, 2)); return true;   // gh36
    case kRowCameraRoll: s.camera_roll = int(std::min<std::size_t>(v, 2)); return true;   // camroll1
    case kRowFinishCamera: s.finish_camera = v != 0 ? 1 : 0; return true;   // finishcam1
    case kRowTakedownCamera: return false;   // takedowncam (held back for a later update: no row)
    case kRowCrashCamera: s.crash_camera = v != 0; return true;     // options3
    case kRowReplayCameraCuts: s.replay_camera_stay = v != 0; return true;   // replaycams
    case kRowDeformation: if (v < std::size(kDeformOrder)) s.deformation = kDeformOrder[v]; return true;   // options3
    case kRowDriverLabels: s.driver_labels = int(std::min<std::size_t>(v, 3)); return true;   // options3
    case kRowRecordReplays: s.record_replays = v ? 1 : 0; return true;   // replay1
    case kRowDeveloperMods: s.developer_mods = v ? 1 : 0; return true;   // tune4
    case kRowDjVoice: s.voices = v ? 1 : 0; return true;   // 1.3.0 VOICES
    case kRowGlyphs: if (v < std::size(kPromptOrder)) s.button_prompts = kPromptOrder[v]; return true;   // mac5
    default: return false;
    }
}

}  // namespace b3settings
