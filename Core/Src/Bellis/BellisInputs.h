/*
 * BellisInputs — fod TRS (tip/ring) + encoder push (pins som sketch_mar20b).
 * BELLIS_FS_SWAP_TIP_RING: 1 = byt logisk tip/ring (kabel spejlvendt).
 */
#ifndef BELLIS_INPUTS_H
#define BELLIS_INPUTS_H

#include "main.h"
#include <cstddef>
#include <cstdint>

/* ===== Input pin mapping (edit here to remap hardware) ===== */
#define ENCODER1_A_PORT ENC1_A_GPIO_Port
#define ENCODER1_A_PIN ENC1_A_Pin
#define ENCODER1_B_PORT ENC1_B_GPIO_Port
#define ENCODER1_B_PIN ENC1_B_Pin
#define ENCODER1_SW_PORT ENC1_SW_GPIO_Port
#define ENCODER1_SW_PIN ENC1_SW_Pin

#define ENCODER2_A_PORT ENC2_A_GPIO_Port
#define ENCODER2_A_PIN ENC2_A_Pin
#define ENCODER2_B_PORT ENC2_B_GPIO_Port
#define ENCODER2_B_PIN ENC2_B_Pin
#define ENCODER2_SW_PORT ENC2_SW_GPIO_Port
#define ENCODER2_SW_PIN ENC2_SW_Pin

#define ENCODER3_A_PORT ENC3_A_GPIO_Port
#define ENCODER3_A_PIN ENC3_A_Pin
#define ENCODER3_B_PORT ENC3_B_GPIO_Port
#define ENCODER3_B_PIN ENC3_B_Pin
#define ENCODER3_SW_PORT ENC3_SW_GPIO_Port
#define ENCODER3_SW_PIN ENC3_SW_Pin

#define ENCODER4_A_PORT ENC4_A_GPIO_Port
#define ENCODER4_A_PIN ENC4_A_Pin
#define ENCODER4_B_PORT ENC4_B_GPIO_Port
#define ENCODER4_B_PIN ENC4_B_Pin
#define ENCODER4_SW_PORT ENC4_SW_GPIO_Port
#define ENCODER4_SW_PIN ENC4_SW_Pin

#define FOOTSWITCH_TIP_PORT FS_TIP_GPIO_Port
#define FOOTSWITCH_TIP_PIN FS_TIP_Pin
#define FOOTSWITCH_RING_PORT FS_RING_GPIO_Port
#define FOOTSWITCH_RING_PIN FS_RING_Pin

#ifndef BELLIS_FS_SWAP_TIP_RING
#define BELLIS_FS_SWAP_TIP_RING 0
#endif

void bellisInputsInit();
/** Kald fra loop() — opdaterer cache af fod. */
void bellisInputsPoll();
/** Alias med tydelig "update"-semantik for main loop integration. */
void bellisInputsUpdate();

bool bellisFsRawTip();
bool bellisFsRawRing();
/** mar20b: btnFreeze — tip uden ring */
bool bellisFsComboFreeze();
/** mar20b: btnDrums — ring uden tip */
bool bellisFsComboDrums();
/** mar20b: btnSeq — tip + ring */
bool bellisFsComboSeq();

/** Encoder tryk: samme som sketch_mar20b — `!digitalRead(ENCn_SW_PIN)` (ingen ekstra filter). */
bool bellisEncSwDown(unsigned idx);

#endif
