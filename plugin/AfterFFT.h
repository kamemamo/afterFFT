// afterFFT Audio Bands: 音声の帯域ごとの強さを出力スライダーのキーフレームにするエフェクト
#pragma once

#define PF_DEEP_COLOR_AWARE 1  // 16bpc のピクセルを受け取る（AE_Effect.h が参照する）

#include "AEConfig.h"
#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_Macros.h"
#include "Param_Utils.h"
#include "AE_EffectCBSuites.h"
#include "AE_GeneralPlug.h"
#include "AEGP_SuiteHandler.h"

// バージョン
#define AFFT_MAJOR_VERSION 0
#define AFFT_MINOR_VERSION 3
#define AFFT_BUG_VERSION 0
#define AFFT_STAGE_VERSION PF_Stage_DEVELOP
#define AFFT_BUILD_VERSION 1

#define AFFT_NAME "afterFFT Audio Bands"
#define AFFT_MATCH_NAME "AFFT AudioBands"
#define AFFT_CATEGORY "afterFFT"

// パラメーターの並び（0 は入力レイヤー）
enum {
    AFFT_INPUT = 0,
    AFFT_AUDIO_LAYER,
    AFFT_FFT_SIZE,
    AFFT_FLOOR_DB,
    AFFT_FLOOR_FROM_PEAK,
    AFFT_ATTACK_MS,
    AFFT_RELEASE_MS,
    AFFT_NORMALIZE,
    AFFT_BANDS_TOPIC_START,
    AFFT_BASS_LOW,
    AFFT_BASS_HIGH,
    AFFT_MID_LOW,
    AFFT_MID_HIGH,
    AFFT_HIGH_LOW,
    AFFT_HIGH_HIGH,
    AFFT_CUSTOM_LOW,
    AFFT_CUSTOM_HIGH,
    AFFT_BANDS_TOPIC_END,
    AFFT_SPECTRUM_TOPIC_START,  // スペクトラム（対数で等分した帯域）の設定
    AFFT_BAND_COUNT,
    AFFT_SPECTRUM_LOW,
    AFFT_SPECTRUM_HIGH,
    AFFT_SPECTRUM_TOPIC_END,
    AFFT_ANALYZE,
    AFFT_OUT_BASS,
    AFFT_OUT_MID,
    AFFT_OUT_HIGH,
    AFFT_OUT_CUSTOM,
    AFFT_OUT_BANDS_TOPIC_START,  // スペクトラムの出力 Band 1〜32
    AFFT_OUT_BAND_FIRST,
    AFFT_OUT_BAND_LAST = AFFT_OUT_BAND_FIRST + 31,
    AFFT_OUT_BANDS_TOPIC_END,
    AFFT_SHOW_METER,
    AFFT_NUM_PARAMS
};

// 保存用の ID（一度リリースしたら変えない）
enum {
    DISK_AUDIO_LAYER = 1,
    DISK_FFT_SIZE,
    DISK_FLOOR_DB,
    DISK_ATTACK_MS,
    DISK_RELEASE_MS,
    DISK_NORMALIZE,
    DISK_BANDS_TOPIC_START,
    DISK_BASS_LOW,
    DISK_BASS_HIGH,
    DISK_MID_LOW,
    DISK_MID_HIGH,
    DISK_HIGH_LOW,
    DISK_HIGH_HIGH,
    DISK_CUSTOM_LOW,
    DISK_CUSTOM_HIGH,
    DISK_BANDS_TOPIC_END,
    DISK_ANALYZE,
    DISK_OUT_BASS,
    DISK_OUT_MID,
    DISK_OUT_HIGH,
    DISK_OUT_CUSTOM,
    DISK_SHOW_METER,
    DISK_FLOOR_FROM_PEAK,  // 0.2.0 で追加（既存の ID を変えないよう末尾に足す）
    // 0.3.0 で追加
    DISK_SPECTRUM_TOPIC_START,
    DISK_BAND_COUNT,
    DISK_SPECTRUM_LOW,
    DISK_SPECTRUM_HIGH,
    DISK_SPECTRUM_TOPIC_END,
    DISK_OUT_BANDS_TOPIC_START,
    DISK_OUT_BANDS_TOPIC_END,
    DISK_OUT_BAND_FIRST,  // ここから 32 個続く
};

constexpr int AFFT_NUM_BANDS = 4;          // Bass / Mid / High / Custom
constexpr int AFFT_MAX_SPECTRUM_BANDS = 32;
static_assert(AFFT_OUT_BAND_LAST - AFFT_OUT_BAND_FIRST + 1 == AFFT_MAX_SPECTRUM_BANDS, "Band 出力の数");

extern "C" {
DllExport PF_Err EffectMain(PF_Cmd cmd,
                            PF_InData* in_data,
                            PF_OutData* out_data,
                            PF_ParamDef* params[],
                            PF_LayerDef* output,
                            void* extra);
}
