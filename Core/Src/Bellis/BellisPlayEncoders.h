/*
 * BellisPlayEncoders — samme Play-ENC-adfærd som sketch_mar20b (pins, ISR, VelocityEncoder, mix-dominans).
 * BellisPlayEncoders.cpp indeholder tilstand + ISR (inkludér denne header fra Bellis- eller mar20b-sketch).
 */
#ifndef BELLIS_PLAY_ENCODERS_H
#define BELLIS_PLAY_ENCODERS_H

#include <cstdint>

/**
 * 0 = afkod drej i loop() (fuld quadrature) — anbefalet på Daisy når EXTI efter audio “dør”.
 * 1 = mar20b-stil: ISR på ENCn_A (CHANGE). Kør attach efter DAISY.begin i sketch.
 */
#ifndef BELLIS_ENCODER_USE_EXTI
#define BELLIS_ENCODER_USE_EXTI 0
#endif

void bellisEncoderQuadratureInit();
/** Kald hver loop() før enc_delta aflæses (når BELLIS_ENCODER_USE_EXTI==0). */
void bellisEncoderQuadraturePoll();

extern volatile float enc_delta[4];

void handleEncoder(int idx);
void ISR_enc1();
void ISR_enc2();
void ISR_enc3();
void ISR_enc4();

extern bool flash_limit_led;

class VelocityEncoder {
public:
  float value, min_val, max_val;
  uint32_t last_tick_time;
  int last_direction;
  uint32_t zero_sticky_until;
  uint32_t center_hold_until;
  int center_hold_dir;

  VelocityEncoder(float start_val, float min_v, float max_val_in);

  bool tick(int direction);
  bool tick(float delta_multiplier);
};

class IntegerEncoder {
public:
  int value, min_val, max_val;
  uint32_t center_hold_until;
  int center_hold_dir;
  IntegerEncoder(int start, int min_v, int max_val_in);
  bool tick(int direction);
  bool tick(float delta_multiplier);
};

extern VelocityEncoder encTempo;

extern VelocityEncoder mixFX;
extern VelocityEncoder mixDrums;
extern VelocityEncoder mixSeq;
extern VelocityEncoder mixBlend;

/** MOM: side L1/L2/L3 × ENC1–4 (mar20b) — datafelter før MOMEngine-lyd.
 *  Matrix: momS{side}e{encoder} — afstem labels/Serial i BellisMenu med dit diagram (delay/reverb/gain per felt).
 *  Når MOMEngine er linket: map samme felter til delay/reverb/grain/shimmer/duck i lydkæden. */
extern VelocityEncoder momS1e1, momS1e2, momS1e3, momS1e4;
extern VelocityEncoder momS2e1, momS2e2, momS2e3, momS2e4;
extern VelocityEncoder momS3e1, momS3e2, momS3e3, momS3e4;

extern IntegerEncoder tdmPulses[4];
extern IntegerEncoder tdmRot[4];
extern IntegerEncoder tdmSound[4];
extern VelocityEncoder tdmDens[4];
extern VelocityEncoder drumParam[4];
extern VelocityEncoder tdmSynthNoise[4];
extern VelocityEncoder tdmSynthDecay[4];
extern VelocityEncoder tdmSynthDrive[4];
extern VelocityEncoder tesDens[4];
extern IntegerEncoder tesRot[4];

extern IntegerEncoder tesPitchShift[4];
extern VelocityEncoder tesEnvMod[4];
extern VelocityEncoder tesDecay[4];
extern VelocityEncoder tesCutoff[4];
void bellisTesSoundCycleStep(int lane, float d);
/** TDM sounds layer: wrap min↔max (ingen “fastlås” ved enderne), flick som velocity. */
void bellisTdmSoundCycleStep(int lane, float d);

/** FTG / guitar (mar20b); i PLAY bruges de kun når fokus FTG — ellers 0. */
extern VelocityEncoder encFlanger;
extern VelocityEncoder encTrem;
extern VelocityEncoder encWow;
extern VelocityEncoder encGliss;
extern VelocityEncoder encFuzz;
extern VelocityEncoder encComp;
/** FTG L1 col 3: tube-screamer-stil OD (audio: bellisTubeDrive før fuzz). */
extern VelocityEncoder encSwell;

void bellisMixHandleDominanceMove(int kind, float d,
                                  VelocityEncoder& mixDrums, VelocityEncoder& mixSeq, VelocityEncoder& mixBlend);

/** Hent den nuværende dominance duck-faktor for guitar (1.0 = normal, < 1.0 = ducked). */
float bellisGetGuitarDominanceDuck();

/** TDM lag 2 (lyde): min. ms mellem gyldige trin — dæmper bounce / overlappende sample-load. */
#ifndef BELLIS_TDM_SOUND_STEP_MIN_MS
#define BELLIS_TDM_SOUND_STEP_MIN_MS 85u
#endif

/**
 * Brug akkumuleret enc_delta (kan være ±2, ±5, …). Standard tick() er 5 ms debounce + ét trin pr. kald →
 * føles dødt i FTG når flere edges lander i samme loop.
 */
void bellisVelocityApplyDelta(VelocityEncoder& enc, float d);
/** heltals-encodere (TDM/TES): samme idé som bellisVelocityApplyDelta. */
void bellisIntegerApplyDelta(IntegerEncoder& enc, float d);

#endif
